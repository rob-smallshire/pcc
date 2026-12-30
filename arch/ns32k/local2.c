/*	$Id$	*/
/*
 * Copyright (c) 2014 Anders Magnusson (ragge@ludd.luth.se).
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

# include "pass2.h"
# include <string.h>
# include <stdlib.h>

/*
 * The assembler accepts instructions in lower case.  That matters here, as
 * most upper case letters are special in the instruction templates.
 */

char *rnames[] = {
	"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
	"r0r1", "r2r3", "r4r5", "r6r7",
	"f0", "f2", "f4", "f6",
	"fp", "sp",
};

#define ISLL(t)		((t) == LONGLONG || (t) == ULONGLONG)
#define ISFP(t)		((t) == FLOAT || (t) == DOUBLE || (t) == LDOUBLE)
#define ISPAIR(r)	((r) >= R0R1 && (r) <= R6R7)
#define LOWREG(r)	(((r) - R0R1) * 2)	/* low register of a pair */

void
deflab(int label)
{
	printf(LABFMT ":\n", label);
}

int stranger(NODE *);

/*
 * Whether this function calls one that keeps no registers, so that it must
 * save all for its own caller, and whether it moves the stack pointer.
 */
static int strangers, movessp;

int
saveall(void)
{
	/* without -xkeepregs all are free for use, and none are saved */
	return strangers || xkeepregs == 0;
}

/*
 * The registers to save, as in [r4,r5].
 */
static void
saveregs(void)
{
	int i, n = 0;

	putchar('[');
	if (xkeepregs && !movessp)
		for (i = R4; i <= R7; i++)
			if (TESTBIT(p2env.p_regs, i))
				printf("%s%s", n++ ? "," : "", rnames[i]);
	putchar(']');
}

/*
 * EXIT takes the registers from where the stack pointer is.  If that has
 * moved, they are among the variables.
 */
static int framesize;

static void
moveregs(int save)
{
	int i, off = framesize;

	if (xkeepregs && movessp)
		for (i = R4; i <= R7; i++, off -= 4)
			if (!TESTBIT(p2env.p_regs, i))
				continue;
			else if (save)
				printf("	movd %s,%d(fp)\n", rnames[i], -off);
			else
				printf("	movd %d(fp),%s\n", -off, rnames[i]);
}

/*
 * A function that calls no other, has no variables on the stack and saves
 * no registers needs no frame.  It finds its arguments by the stack pointer,
 * which has not moved: 4 bytes less, as the frame pointer isn't there.
 */
static int frameless, needframe;

static void
findframe(NODE *p, void *arg)
{
	NODE *l;
	int o = p->n_op;

	if (callop(o) || o == STASG || o == XASM || o == FUNARG || o == STARG)
		needframe = 1;
	if (o == REG && (regno(p) == FPREG || regno(p) == STKREG))
		needframe++;
	/* but here it's the base of an argument's address */
	if (o == UMUL && (l = p->n_left)->n_op == PLUS &&
	    l->n_left->n_op == REG && regno(l->n_left) == FPREG &&
	    l->n_right->n_op == ICON)
		needframe--;
	if (o == OREG && R2TEST(regno(p)) && p->n_name[0] == '\0' &&
	    R2UPK1(regno(p)) == FPREG && !VIAFRAME(regno(p)))
		needframe = 1000;
}

void
prologue(struct interpass_prolog *ipp)
{
	struct interpass *ip;
	int i, sz = p2maxautooff;

	if (sz >= AUTOINIT/SZCHAR)
		sz -= AUTOINIT/SZCHAR;
	framesize = (sz + 3) & ~3;
	needframe = framesize || movessp;
	if (xkeepregs)
		for (i = R4; i <= R7; i++)
			if (TESTBIT(p2env.p_regs, i))
				needframe = 1;
	if (!needframe)
		DLIST_FOREACH(ip, &p2env.ipole, qelem) {
			if (ip->type == IP_NODE)
				walkf(ip->ip_node, findframe, 0);
			else if (ip->type == IP_ASM)
				needframe = 1000;
			if (needframe)
				break;
		}
	if ((frameless = !needframe))
		return;
	if (xkeepregs && movessp)
		framesize += 16;
	printf("	enter ");
	saveregs();
	printf(",%d\n", framesize);
	moveregs(1);
}

void
eoftn(struct interpass_prolog *ipp)
{
	int flags;

	if (ipp->ipp_ip.ip_lbl == 0)
		return; /* no code needs to be generated */

	/* The caller removes the arguments */
	flags = p2env.ipp->ipp_flags;
	if (!frameless) {
		moveregs(0);
		printf("	exit ");
		saveregs();
		printf("\n");
	}
	frameless = 0;
	if (flags & IF_NEAR)
		printf("	ret %d\n", NEARWORDS(flags) * 4);
	else
		printf("	rxp 0\n");
}

/*
 * add/sub/...  f is the length of the operands.
 */
void
hopcode(int f, int o)
{
	char *str;

	switch (o) {
	case PLUS: str = "add"; break;
	case MINUS: str = "sub"; break;
	case MUL: str = "mul"; break;
	case DIV: str = "div"; break;
	case AND: str = "and"; break;
	case OR: str = "or"; break;
	case ER: str = "xor"; break;
	default:
		comperr("hopcode2: %d", o);
		str = 0; /* XXX gcc */
	}
	printf("%s%c", str, f);
}

/*
 * Return type size in bytes.
 */
int
tlen(NODE *p)
{
	TWORD t = p->n_type;

	if (t == CHAR || t == UCHAR)
		return 1;
	if (t == SHORT || t == USHORT)
		return 2;
	return szty(t) * 4;
}

/*
 * Whether some code of this function may be too far for a word.
 */
static int nnodes, faraway;
#define	NODEBYTES	8	/* no more than this on average */

static void
countnode(NODE *p, void *arg)
{
	nnodes++;
	if (callop(p->n_op) && stranger(p))
		strangers = 1;
	if (p->n_op == ASSIGN && p->n_left->n_op == REG &&
	    regno(p->n_left) == STKREG)
		movessp = 1;
}

/*
 * The jump table of a switch: distances from the case instruction.  The
 * first label is for the numbers without a case.
 */
static int *swlabels, swmax;

static void
swsize(NODE *p, void *arg)
{
	if (p->n_op == SWCASE && getlval(p) > swmax)
		swmax = (int)getlval(p);
}

static void
swfill(NODE *p, void *arg)
{
	if (p->n_op == SWCASE)
		swlabels[(int)getlval(p)] = regno(p);
}

static void
swstmt(NODE *p)
{
	int i, other, here = getlab2(), table = getlab2();

	swmax = 0;
	walkf(p->n_right, swsize, 0);
	swlabels = tmpalloc((swmax + 1) * sizeof(int));
	other = regno(p->n_right->n_left);
	for (i = 0; i <= swmax; i++)
		swlabels[i] = other;
	walkf(p->n_right->n_right, swfill, 0);

	deflab(here);
	printf("	case%c " LABFMT "[%s:%c]\n", faraway ? 'd' : 'w', table,
	    rnames[regno(p->n_left)], faraway ? 'd' : 'w');
	deflab(table);
	for (i = 0; i <= swmax; i++)
		printf("%s" LABFMT "-" LABFMT "%s", i % 8 ? "," :
		    faraway ? "	.sdouble " : "	.sword ", swlabels[i], here,
		    i % 8 == 7 || i == swmax ? "\n" : "");
}

int
fldexpand(NODE *p, int cookie, char **cp)
{
	comperr("fldexpand");
	return 0;
}

/*
 * The letter for the length of an operand of type t.
 */
static int
lenchar(TWORD t)
{
	switch (t) {
	case CHAR:
	case UCHAR:
		return 'b';
	case SHORT:
	case USHORT:
		return 'w';
	case FLOAT:
		return 'f';
	case DOUBLE:
	case LDOUBLE:
		return 'l';
	}
	return 'd';
}

static int
isquick(NODE *p)
{
	return p->n_op == ICON && p->n_name[0] == '\0' &&
	    getlval(p) >= -8 && getlval(p) <= 7;
}

/*
 * Value of a constant as its type sees it.
 */
static int
convalue(NODE *p)
{
	CONSZ val = getlval(p);

	switch (p->n_type) {
	case CHAR: return (signed char)val;
	case UCHAR: return (unsigned char)val;
	case SHORT: return (short)val;
	case USHORT: return (unsigned short)val;
	}
	return (int)val;
}

/*
 * Copy sz bytes from where r1 points to where r2 points.
 */
static void
blkcopy(int sz)
{
	if (sz >= 4) {
		printf("	%s %d,r0\n", sz/4 < 8 ? "movqd" : "movd", sz/4);
		printf("	movsd\n");
	}
	/* r1 and r2 now point to the rest */
	if (sz & 2)
		printf("	movw 0(r1),0(r2)\n");
	if (sz & 1)
		printf("	movb %d(r1),%d(r2)\n", sz & 2, sz & 2);
}

static int
strsize(NODE *p)
{
	return attr_find(p->n_ap, ATTR_P2STRUCT)->iarg(0);
}

/*
 * Offset below FP of the space for the struct that a call returns.
 * The alignment is not needed, so fixcalls() puts this in its place.
 */
#define strbuf(p)	attr_find((p)->n_ap, ATTR_P2STRUCT)->iarg(1)

/*
 * Compare two 64-bit numbers and branch.
 */
static void
twollcomp(NODE *p)
{
	int o = p->n_op;
	int e = p->n_label;
	int s = getlab2();

	expand(p, 0, "	cmpd UL,UR\n");
	switch (o) {
	case EQ:
		cbgen(NE, s);
		break;
	case NE:
		cbgen(NE, e);
		break;
	case LT:
	case LE:
		cbgen(LT, e);
		cbgen(GT, s);
		o += ULE-LE;
		break;
	case GT:
	case GE:
		cbgen(GT, e);
		cbgen(LT, s);
		o += ULE-LE;
		break;
	case ULT:
	case ULE:
		cbgen(ULT, e);
		cbgen(UGT, s);
		break;
	case UGT:
	case UGE:
		cbgen(UGT, e);
		cbgen(ULT, s);
		break;
	}
	/* The low halves are always compared as unsigned */
	expand(p, 0, "	cmpd AL,AR\n");
	cbgen(o, e);
	deflab(s);
}

/*
 * CMPi sets the flags for src1 compared with src2, so that these
 * test "left op right".
 */
static char *
ccbranches[] = {
	"beq",
	"bne",
	"ble",
	"blt",
	"bge",
	"bgt",
	"bls",
	"blo",
	"bhs",
	"bhi",
};

/*
 * Load a 64-bit operand src into the register pair dst.
 * The address of src may use the registers of the pair.
 */
static void
loadpair(NODE *src, NODE *dst)
{
	int lo, r = src->n_rval, used = 0;

	lo = LOWREG(regno(dst));
	if (src->n_op == OREG) {
		if (R2TEST(r))
			used = (R2UPK1(r) & ~1) == lo || (R2UPK2(r) & ~1) == lo;
		else
			used = r < R0R1 && (r & ~1) == lo;
	}
	if (used) {
		printf("	addr ");
		adrput(stdout, src);
		printf(",r%d\n	movd 4(r%d),r%d\n	movd 0(r%d),r%d\n",
		    lo, lo, lo+1, lo, lo);
		return;
	}
	if (src->n_op == ICON) {
		int v = (int)getlval(src), h = (int)(getlval(src) >> 32);

		printf("	mov%sd %d,r%d\n", v >= -8 && v <= 7 ? "q" : "",
		    v, lo);
		printf("	mov%sd %d,r%d\n", h >= -8 && h <= 7 ? "q" : "",
		    h, lo+1);
		return;
	}
	printf("	movd ");
	adrput(stdout, src);
	printf(",r%d\n	movd ", lo);
	upput(src, SZLONG);
	printf(",r%d\n", lo+1);
}

/*
 * The number of the bit that is set in v, if it is the only one.
 */
static int
bitnumber(int v)
{
	unsigned int u = v;
	int n;

	if (u == 0 || (u & (u - 1)))
		return -1;
	for (n = 0; u >>= 1; n++)
		;
	return n;
}

/*
 * TBITi numbers the bits of memory from the address on, but those of a
 * register modulo its length.  The result is in the flag F: see cbgen().
 */
static int bittest;

static void
testbit(NODE *p, int v)
{
	int n = bitnumber(p->n_type == CHAR || p->n_type == UCHAR ? v & 255 :
	    p->n_type == SHORT || p->n_type == USHORT ? v & 65535 : v);

	bittest = 1;
	if (p->n_op == REG) {
		printf("%c %d,%s", n < 8 ? 'b' : n < 16 ? 'w' : 'd', n,
		    rnames[p->n_rval]);
		return;
	}
	printf("b %d,", n & 7);
	setlval(p, getlval(p) + n / 8);
	adrput(stdout, p);
	setlval(p, getlval(p) - n / 8);
}

/*
 * Multiply AL by v into A1 in no more than so many instructions, each of
 * which has A1 multiplied by something so far.  Without p, only tell
 * whether that is possible.
 */
#define MULSTEPS	3

static int
factor(NODE *p, int v, int steps)
{
	static int odd[] = { 3, 5, 9 };
	unsigned int u = v;
	int i, s;

	if (u == 1) {
		if (p)
			expand(p, 0, "	movd AL,A1\n");
		return 1;
	}
	if (u == 0 || steps-- == 0)
		return 0;
	if ((u & 1) == 0) {
		for (s = 0; (u & 1) == 0; s++)
			u >>= 1;
		if (factor(NULL, u, steps) == 0)
			return 0;
		if (p) {
			factor(p, u, steps);
			if (s == 1)
				expand(p, 0, "	addd A1,A1\n");
			else
				printf("	ashd %d,", s), expand(p, 0, "A1\n");
		}
		return 1;
	}
	for (i = 0; i < 3; i++)
		if (u == odd[i]) {
			if (p)
				printf("	addr 0("), expand(p, 0, "AL)[AL:"),
				    printf("%c],", "wdq"[i]),
				    expand(p, 0, "A1\n");
			return 1;
		}
	for (i = 0; i < 3; i++) {
		if (u % odd[i] == 0 && factor(NULL, u / odd[i], steps)) {
			if (p) {
				factor(p, u / odd[i], steps);
				printf("	addr 0("), expand(p, 0, "A1)[A1:"),
				    printf("%c],", "wdq"[i]),
				    expand(p, 0, "A1\n");
			}
			return 1;
		}
		/* AL + 2, 4 or 8 times what was in A1 */
		if ((u - 1) % (2 << i) == 0 &&
		    factor(NULL, (u - 1) / (2 << i), steps)) {
			if (p) {
				factor(p, (u - 1) / (2 << i), steps);
				printf("	addr 0("), expand(p, 0, "AL)[A1:"),
				    printf("%c],", "wdq"[i]),
				    expand(p, 0, "A1\n");
			}
			return 1;
		}
	}
	for (i = -1; i < 2; i += 2)
		if (factor(NULL, u + i, steps)) {
			if (p) {
				factor(p, u + i, steps);
				expand(p, 0, i < 0 ? "	addd AL,A1\n" :
				    "	subd AL,A1\n");
			}
			return 1;
		}
	return 0;
}

void
zzzcode(NODE *p, int c)
{
	NODE *l;
	int lab, sz;

	switch (c) {
	case 'A': /* length of the result */
		putchar(lenchar(p->n_type));
		break;

	case 'L': /* length of the left operand */
	case 'R': /* length of the right operand */
		putchar(lenchar(getlr(p, c)->n_type));
		break;

	case 'B': /* remove the arguments of a call */
		l = p->n_left;
		if (l->n_op == ICON && l->n_name[0] == NEARMARK)
			break;		/* RET did that */
#ifdef GCC_COMPAT
		/* Panos's own procedures do that themselves */
		if (attr_find(p->n_left->n_ap, GCC_ATYP_STDCALL))
			break;
#endif
		if (p->n_qual)
			printf("	adjsp%c %d\n", p->n_qual <= 128 ? 'b' :
			    p->n_qual <= 32768 ? 'w' : 'd', -(int)p->n_qual);
		break;

	case 'C': /* widening move */
		l = getlr(p, 'L');
		printf("mov%c%c%c", l->n_type == CHAR || l->n_type == SHORT ?
		    'x' : 'z', lenchar(l->n_type),
		    p->n_type == SHORT || p->n_type == USHORT ? 'w' : 'd');
		break;

	case 'D': /* address of a variable or function */
		l = getlr(p, 'L');
		if (l->n_name[0] == NEARMARK)
			comperr("address of %s", l->n_name+1);
		if (l->n_name[0] == FTNMARK)
			printf("lxpd %s", l->n_name+1);
		else
			expand(p, 0, "addr AL");
		break;

	case 'I': /* move to a register or memory from the right operand */
	case 'H': /* from the left */
		l = getlr(p, c == 'I' ? 'R' : 'L');
		/* ADDR @N is three bytes shorter than MOVD N, or two */
		if (l->n_op == ICON && lenchar(p->n_type) == 'd' &&
		    convalue(l) > 7 && convalue(l) < 8192)
			printf("addr @");
		else
			printf("mov%s%c ", isquick(l) ? "q" : "",
			    lenchar(p->n_type));
		break;

	case 'O': /* length that has the bits of a constant */
		printf("%c", convalue(getlr(p, 'R')) & ~255 ? 'w' : 'b');
		break;

	case 'c': /* length, and which bits to clear */
		sz = ~convalue(getlr(p, 'R'));
		printf("%c %d,", sz & ~255 ? 'w' : 'b', sz);
		break;

	case 'X': /* test a bit */
		testbit(getlr(p, 'L'), convalue(getlr(p, 'R')));
		break;

	case 'S': /* round towards zero, before a shift */
		lab = getlab2();
		expand(p, 0, "	cmpqd 0,A1\n");
		cbgen(LE, lab);
		sz = convalue(getlr(p, 'R')) - 1;
		if (sz < 8)
			printf("	addqd %d,", sz);
		else
			printf("	addr %d", sz), expand(p, 0, "(A1),");
		expand(p, 0, "A1\n");
		deflab(lab);
		break;

	case 'E': /* shift right to divide by a power of two */
		printf("%d", -bitnumber(convalue(getlr(p, 'R'))));
		break;

	case 'G': /* mask for the remainder */
		printf("%d", convalue(getlr(p, 'R')) - 1);
		break;

	case 'q': /* the remainder of a negative number */
		lab = getlab2();
		expand(p, 0, "	cmpqd 0,AL\n");
		cbgen(LE, lab);
		expand(p, 0, "	cmpqd 0,A1\n");
		cbgen(EQ, lab);
		expand(p, 0, "	addr ZN(A1),A1\n");
		deflab(lab);
		break;

	case 'm': /* move the left operand to where the result will be */
		l = getlr(p, 'L');
		if (l->n_op != REG || regno(l) != regno(getlr(p, '1')))
			expand(p, 0, "	movd AL,A1\n");
		break;

	case 'Y': /* multiply by a constant */
		sz = convalue(getlr(p, 'R'));
		for (lab = 1; factor(NULL, sz, lab) == 0; lab++)
			;
		factor(p, sz, lab);
		break;

	case 'T': /* set a double word to the truth of a compare */
		printf("s%sd", ccbranches[p->n_op-EQ]+1);
		break;

	case 'W': /* jump through a table */
		swstmt(p);
		break;

	case 'J': /* 64-bit compare */
		twollcomp(p);
		break;

	case 'K': /* name of a called function */
		l = getlr(p, 'L');
		if (l->n_name[0] == '\0')
			comperr("call of a constant");
		if (l->n_name[0] == NEARMARK)
			printf("bsr %s", l->n_name + 1);
		else
			printf("cxp %s", l->n_name + (l->n_name[0] == FTNMARK));
		break;

	case 'M': /* load a register pair */
		if (p->n_op == ASSIGN)
			loadpair(p->n_right, p->n_left);
		else
			loadpair(getlr(p, 'L'), getlr(p, '1'));
		break;

	case 'N': /* negated constant */
		printf("%d", -convalue(getlr(p, 'R')));
		break;

	case 'P': /* tell where to put a returned struct */
		printf("	addr %d(fp),tos\n", -strbuf(p));
		break;

	case 'F': /* address of the returned struct */
		printf("	addr %d(fp),", -strbuf(p));
		expand(p, 0, "A1\n");
		break;

	case 'Q': /* struct assignment; the source is in r1 */
		expand(p, 0, "	addr AL,r2\n");
		blkcopy(strsize(p));
		break;

	case 'U': /* unsigned to floating point */
		lab = getlab2();
		expand(p, 0, "	movdZA AL,A1\n	cmpqd 0,AL\n");
		cbgen(LE, lab);
		expand(p, 0, "	addZA 4294967296.0,A1\n");
		deflab(lab);
		break;

	case 'V': /* floating point to unsigned */
		lab = getlab2();
		sz = getlab2();
		expand(p, 0, "	cmpZL AL,2147483648.0\n");
		cbgen(GE, lab);
		expand(p, 0, "	truncZLd AL,A1\n");
		printf("	br " LABFMT "\n", sz);
		deflab(lab);
		expand(p, 0, "	movZL AL,A2\n	subZL 2147483648.0,A2\n"
		    "	truncZLd A2,A1\n	xord -2147483648,A1\n");
		deflab(sz);
		break;

	default:
		comperr("zzzcode %c", c);
	}
}

/*
 * Does the bitfield shape match?
 */
int
flshape(NODE *p)
{
	comperr("flshape");
	return 0;
}

/* INTEMP shapes must not contain any temporary registers */
int
shtemp(NODE *p)
{
	return 0;
}

void
adrcon(CONSZ val)
{
	printf(CONFMT, val);
}

void
conput(FILE *fp, NODE *p)
{
	if (p->n_op != ICON)
		comperr("illegal conput, p %p", p);
	if (p->n_name[0]) {
		fprintf(fp, "%s", p->n_name + ISMARK(p->n_name[0]));
		if (getlval(p))
			fprintf(fp, "%+d", (int)getlval(p));
	} else
		fprintf(fp, "%d", convalue(p));
}

/*ARGSUSED*/
void
insput(NODE *p)
{
	comperr("insput");
}

/*
 * Write out the upper address, like the upper register of a 2-register
 * reference, or the next memory location.
 */
void
upput(NODE *p, int size)
{
	switch (p->n_op) {
	case REG:
		if (!ISPAIR(p->n_rval))
			comperr("upput reg %d", p->n_rval);
		printf("r%d", LOWREG(p->n_rval) + 1);
		break;
	case NAME:
	case OREG:
		setlval(p, getlval(p) + 4);
		adrput(stdout, p);
		setlval(p, getlval(p) - 4);
		break;
	case ICON:
		printf("%d", (int)(getlval(p) >> 32));
		break;
	default:
		comperr("upput bad op %d size %d", p->n_op, size);
	}
}

void
adrput(FILE *io, NODE *p)
{
	int r;

	/* output an address, with offsets, from p */
	switch (p->n_op) {
	case NAME:
		if (p->n_name[0] == '\0') {
			fprintf(io, "@%d", (int)getlval(p));
			return;
		}
		fprintf(io, "%s", p->n_name + ISMARK(p->n_name[0]));
		if (getlval(p))
			fprintf(io, "%+d", (int)getlval(p));
		return;

	case OREG:
		r = p->n_rval;
		if (p->n_name[0]) {
			/* with an index: see myormake() */
			fprintf(io, "%s", p->n_name);
			if (getlval(p))
				fprintf(io, "%+d", (int)getlval(p));
			fprintf(io, "[%s:%c]", rnames[R2UPK2(r)],
			    "bwdq"[R2UPK3(r) & 3]);
			return;
		}
		if (VIAFRAME(r)) {
			fprintf(io, "%d(%d(%s))", (int)getlval(p),
			    VIAOFFSET(r) - (frameless ? 4 : 0),
			    rnames[frameless ? STKREG : FPREG]);
			if (R2UPK2(r) != FPREG)
				fprintf(io, "[%s:%c]", rnames[R2UPK2(r)],
				    "bwdq"[R2UPK3(r) & 3]);
			return;
		}
		fprintf(io, "%d", (int)getlval(p) -
		    (frameless && r == FPREG ? 4 : 0));
		if (R2TEST(r))
			fprintf(io, "(%s)[%s:%c]", rnames[R2UPK1(r)],
			    rnames[R2UPK2(r)], "bwdq"[R2UPK3(r)]);
		else
			fprintf(io, "(%s)", rnames[frameless && r == FPREG ? STKREG : r]);
		return;

	case ADDROF:		/* SADDRESS */
		adrput(io, p->n_left);
		return;

	case PLUS:
	case MINUS:
		fprintf(io, "%d(%s)", (int)(p->n_op == PLUS ?
		    getlval(p->n_right) : -getlval(p->n_right)),
		    rnames[p->n_left->n_rval]);
		return;

	case ICON:
		/* addressable value of the constant */
		conput(io, p);
		return;

	case REG:
		if (ISPAIR(p->n_rval))
			fprintf(io, "r%d", LOWREG(p->n_rval));
		else
			fprintf(io, "%s", rnames[p->n_rval]);
		return;

	default:
		comperr("illegal address, op %d, node %p", p->n_op, p);
	}
}

/*   printf conditional and unconditional branches */
void
cbgen(int o, int lab)
{
	if (o < EQ || o > UGT)
		comperr("bad conditional branch: %s", opst[o]);
	if (bittest) {
		bittest = 0;
		printf("	%s " LABFMT "\n", o == EQ ? "bfc" : "bfs", lab);
		return;
	}
	printf("	%s " LABFMT "\n", ccbranches[o-EQ], lab);
}

/*
 * Support routines for what the processor can't do in a few instructions.
 * The names are those of gcc's library.
 */
static NODE *
helper(char *name, TWORD t)
{
	NODE *p;
	char *s;

	printf("	.importp _%s = '%s'\n", name, name);
	s = tmpalloc(strlen(name) + 3);
	s[0] = FTNMARK;
	s[1] = '_';
	strcpy(s+2, name);
	p = mklnode(ICON, 0, 0, FTN|t);
	p->n_name = s;
	return p;
}

static void
mkcall(NODE *p, char *name)
{
	p->n_op = CALL;
	p->n_right = mkunode(FUNARG, p->n_left, 0, p->n_left->n_type);
	p->n_left = helper(name, p->n_type);
}

static void
mkcall2(NODE *p, char *name)
{
	p->n_op = CALL;
	p->n_right = mkunode(FUNARG, p->n_right, 0, p->n_right->n_type);
	p->n_left = mkunode(FUNARG, p->n_left, 0, p->n_left->n_type);
	p->n_right = mkbinode(CM, p->n_left, p->n_right, INT);
	p->n_left = helper(name, p->n_type);
}

/*
 * The FPU traps infinities, NaNs and overflow, so with -xieee functions do
 * all that may be given them or give them.  Pass 1 has changed the
 * comparisons.  Conversions from integers need no care.
 */
static void
ieeecalls(NODE *p)
{
	TWORD t = p->n_type, lt;
	int f = t == FLOAT;
	NODE *l;

	switch (p->n_op) {
	case PLUS:
		if (ISFP(t))
			mkcall2(p, f ? "__addsf3" : "__adddf3");
		break;
	case MINUS:
		if (ISFP(t))
			mkcall2(p, f ? "__subsf3" : "__subdf3");
		break;
	case MUL:
		if (ISFP(t))
			mkcall2(p, f ? "__mulsf3" : "__muldf3");
		break;
	case DIV:
		if (ISFP(t))
			mkcall2(p, f ? "__divsf3" : "__divdf3");
		break;
	case UMINUS:
		if (ISFP(t))
			mkcall(p, f ? "__negsf2" : "__negdf2");
		break;

	case SCONV:
		lt = p->n_left->n_type;
		if (!ISFP(lt))
			break;
		if (ISFP(t)) {
			if (f && lt != FLOAT)
				mkcall(p, "__truncdfsf2");
			else if (!f && lt == FLOAT)
				mkcall(p, "__extendsfdf2");
			break;
		}
		if (lt == FLOAT) {
			l = mkunode(SCONV, p->n_left, 0, DOUBLE);
			mkcall(l, "__extendsfdf2");
			p->n_left = l;
		}
		if (ISLL(t))
			break;		/* fixcalls() does the rest */
		if (t == INT || t == UNSIGNED)
			mkcall(p, t == INT ? "__fixdfsi" : "__fixunsdfsi");
		else {
			l = mkunode(SCONV, p->n_left, 0, INT);
			mkcall(l, "__fixdfsi");
			p->n_left = l;
		}
		break;

	case EQ:
	case NE:
	case LT:
	case LE:
	case GT:
	case GE:
		if (ISFP(p->n_left->n_type))
			comperr("floating point comparison with -xieee");
		break;
	}
}
/*
 * Is it an unsigned number of 32 bits, converted to 64?
 */
static int
widened(NODE *p)
{
	return p->n_op == SCONV &&
	    (p->n_left->n_type == UNSIGNED || p->n_left->n_type == ULONG);
}


static void
fixcalls(NODE *p, void *arg)
{
	TWORD t = p->n_type, lt;

	if (xieee)
		ieeecalls(p);

	switch (p->n_op) {
	case STCALL:
	case USTCALL:
		/*
		 * Each call has its own space: the address may be passed on
		 * to another function, together with that of another struct.
		 */
		p2autooff += (strsize(p) + 3) & ~3;
		if (p2autooff > p2maxautooff)
			p2maxautooff = p2autooff;
		strbuf(p) = p2autooff;
		break;

	case DIV:
		if (ISLL(t))
			mkcall2(p, t == LONGLONG ? "__divdi3" : "__udivdi3");
		break;
	case MOD:
		if (ISLL(t))
			mkcall2(p, t == LONGLONG ? "__moddi3" : "__umoddi3");
		break;
	case MUL:
		if (!ISLL(t))
			break;
		if (widened(p->n_left) && widened(p->n_right))
			/* meid needs only the low half of the left */
			p->n_right = nfree(p->n_right);
		else
			mkcall2(p, "__muldi3");
		break;
	case LS:
		if (ISLL(t))
			mkcall2(p, "__ashldi3");
		break;
	case RS:
		if (ISLL(t))
			mkcall2(p, t == LONGLONG ? "__ashrdi3" : "__lshrdi3");
		break;

	case SCONV:
		lt = p->n_left->n_type;
		if (ISLL(t) && ISFP(lt)) {
			if (t == LONGLONG)
				mkcall(p, lt == FLOAT ?
				    "__fixsfdi" : "__fixdfdi");
			else
				mkcall(p, lt == FLOAT ?
				    "__fixunssfdi" : "__fixunsdfdi");
		} else if (ISFP(t) && ISLL(lt)) {
			if (lt == LONGLONG)
				mkcall(p, t == FLOAT ?
				    "__floatdisf" : "__floatdidf");
			else
				mkcall(p, t == FLOAT ?
				    "__floatundisf" : "__floatundidf");
		}
		break;
	}
}

/*
 * The address of a symbol can't be an immediate operand: the linker
 * decides where data is, and code must work anywhere.  So turn it into
 * the address of a variable, except for the target of a call.
 */
static void
fixaddrs(NODE *p, int iscall)
{
	NODE *l;
	int o = p->n_op;

	if (o == XASM || o == XARG)
		return;
	if (o == ICON && p->n_name[0] != '\0' && !iscall) {
		l = mklnode(NAME, getlval(p), 0, p->n_type);
		l->n_name = p->n_name;
		p->n_op = ADDROF;
		p->n_name = "";
		p->n_rval = 0;
		p->n_left = l;
		return;
	}
	if (optype(o) == BITYPE)
		fixaddrs(p->n_right, 0);
	if (optype(o) != LTYPE)
		fixaddrs(p->n_left, callop(o));
}

static int
constant(NODE *p)
{
	return p->n_op == ICON && p->n_name[0] == '\0';
}

/*
 * If p is a sum with a constant, return the rest and add that to *cp.
 */
static NODE *
unsum(NODE *p, int *cp)
{
	NODE *l;

	if ((p->n_op != PLUS && p->n_op != MINUS) || !constant(p->n_right) ||
	    tlen(p) != 4 || tlen(p->n_left) != 4)
		return p;
	*cp += p->n_op == PLUS ? convalue(p->n_right) : -convalue(p->n_right);
	l = p->n_left;
	nfree(p->n_right);
	nfree(p);
	return l;
}

/*
 * The least and greatest numbers of a type shorter than INT.
 */
static int
within(int v, TWORD t)
{
	switch (t) {
	case CHAR: return v >= -128 && v <= 127;
	case UCHAR: return v >= 0 && v <= 255;
	case SHORT: return v >= -32768 && v <= 32767;
	case USHORT: return v >= 0 && v <= 65535;
	}
	return 0;
}

/*
 * Is it a variable of t's size that was made an INT?
 */
static int
same_size(NODE *p, TWORD t)
{
	int o;

	if (p->n_op != SCONV || tlen(p) != 4 || ISFP(p->n_type))
		return 0;
	p = p->n_left;
	o = p->n_op;
	return p->n_type >= CHAR && p->n_type <= USHORT &&
	    (p->n_type <= UCHAR) == (t <= UCHAR) &&
	    (o == TEMP || o == REG || o == NAME || o == OREG || o == UMUL);
}

#define	fieldmask(n)	((n) >= 32 ? ~0U : (1U << (n)) - 1)

/*
 * Whether p takes an unsigned field from a word, as (x << a) >> b.
 * Return the word and how far up the field is.
 */
static NODE *
isfield(NODE *p, int *off)
{
	NODE *l = p->n_left;
	int a, b;

	if (p->n_op != RS || p->n_type != UNSIGNED || !constant(p->n_right) ||
	    l->n_op != LS || !constant(l->n_right) || tlen(l) != 4)
		return NULL;
	a = convalue(l->n_right);
	b = convalue(p->n_right);
	if (a < 0 || b < a || b > 31)
		return NULL;
	*off = b - a;
	return l->n_left;
}

static int
opposite(int o)
{
	static int ops[] = { NE, EQ, GT, GE, LT, LE, UGT, UGE, ULT, ULE };

	return ops[o - EQ];
}

/*
 * Make trees that suit the instructions.  This is before registers are
 * assigned.
 */
static void
improve(NODE *p, void *arg)
{
	NODE *l, *r;
	TWORD t;
	int c, k;

	/* constants on the right */
	if (p->n_op >= EQ && p->n_op <= UGT && constant(p->n_left) &&
	    !constant(p->n_right)) {
		static int mirror[] = { EQ, NE, GE, GT, LE, LT, UGE, UGT, ULE, ULT };

		l = p->n_left;
		p->n_left = p->n_right;
		p->n_right = l;
		p->n_op = mirror[p->n_op - EQ];
	}

	switch (p->n_op) {
	case FUNARG:
		/* a byte or short is widened on its way to the stack */
		l = p->n_left;
		if (l->n_op == SCONV && tlen(l) == 4 && !ISFP(l->n_type) &&
		    l->n_left->n_type >= CHAR && l->n_left->n_type <= USHORT)
			p->n_left = nfree(l);
		break;

	case RS:
		/* (x << 24) >> 24 is a mask */
		if ((l = isfield(p, &c)) != NULL && c == 0) {
			k = 32 - convalue(p->n_right);
			nfree(p->n_left->n_right);
			nfree(p->n_left);
			p->n_op = AND;
			p->n_left = l;
			setlval(p->n_right, fieldmask(k));
		}
		break;

	case ASSIGN:
		/* a short sum needs no more than the short operands */
		t = p->n_left->n_type;
		r = p->n_right;
		/* and a widened byte is stored as it was */
		if (t >= CHAR && t <= USHORT && r->n_op == SCONV &&
		    r->n_type == t && same_size(r->n_left, t)) {
			r = nfree(r);
			p->n_right = nfree(r);
			p->n_right->n_type = t;
			break;
		}
		if (t < CHAR || t > USHORT || r->n_op != SCONV ||
		    r->n_type != t)
			break;
		l = r->n_left;
		if ((l->n_op != PLUS && l->n_op != MINUS && l->n_op != AND &&
		    l->n_op != OR && l->n_op != ER) || tlen(l) != 4 ||
		    !same_size(l->n_left, t) ||
		    (!constant(l->n_right) && !same_size(l->n_right, t)))
			break;
		p->n_right = nfree(r);
		l->n_type = t;
		l->n_left = nfree(l->n_left);
		l->n_left->n_type = t;
		if (constant(l->n_right)) {
			c = convalue(l->n_right);
			setlval(l->n_right, t <= UCHAR ? (signed char)c :
			    (short)c);
			/* signed, so that -2 stays a quick operand */
			l->n_right->n_type = t <= UCHAR ? CHAR : SHORT;
		} else {
			l->n_right = nfree(l->n_right);
			l->n_right->n_type = t;
		}
		break;

	case SCONV:
		/* The same bits: not a copy.  Some operators need their type. */
		l = p->n_left;
		if (tlen(p) != 4 || tlen(l) != 4 || ISFP(p->n_type) ||
		    ISFP(l->n_type))
			break;
		switch (l->n_op) {
		case REG: case TEMP: case NAME: case OREG: case UMUL:
		case PLUS: case MINUS: case MUL: case LS:
		case AND: case OR: case ER: case COMPL: case UMINUS:
			t = p->n_type;
			*p = *l;
			p->n_type = t;
			nfree(l);
		}
		break;

	case EQ:
	case NE:
		/* only the bits matter */
		while (constant(p->n_right) && (l = p->n_left)->n_op == SCONV &&
		    tlen(l) == 4 && tlen(l->n_left) == 4 &&
		    !ISFP(l->n_type) && !ISFP(l->n_left->n_type))
			p->n_left = nfree(l);
		/* compare a field where it is, with a mask */
		if (constant(p->n_right) &&
		    (l = isfield(p->n_left, &c)) != NULL) {
			r = p->n_left;
			k = 32 - convalue(r->n_right);
			if (((unsigned)convalue(p->n_right) & ~fieldmask(k)) == 0) {
				nfree(r->n_left->n_right);
				nfree(r->n_left);
				r->n_op = AND;
				r->n_left = l;
				setlval(r->n_right, (int)(fieldmask(k) << c));
				r->n_right->n_type = UNSIGNED;
				setlval(p->n_right,
				    (int)((unsigned)convalue(p->n_right) << c));
			}
		}
		/* is the result of a comparison true or false? */
		if (constant(p->n_right) && (c = convalue(p->n_right),
		    c == 0 || c == 1)) {
			l = p->n_left;
			while (l->n_op == SCONV && !ISFP(l->n_type))
				l = l->n_left;
			if (l->n_op >= EQ && l->n_op <= UGT) {
				k = l->n_op;
				if ((p->n_op == NE) == c)
					k = opposite(k);
				while (p->n_left != l)
					p->n_left = nfree(p->n_left);
				nfree(p->n_right);
				p->n_left = l->n_left;
				p->n_right = l->n_right;
				p->n_op = k;
				nfree(l);
				improve(p, arg);
				break;
			}
		}
		/* one bit that is set isn't clear */
		l = p->n_left;
		if (l->n_op == AND && constant(l->n_right) &&
		    constant(p->n_right) && tlen(l) == 4) {
			k = convalue(l->n_right);
			c = convalue(p->n_right);
			if (k != 0 && c == k && (k & (k - 1)) == 0) {
				setlval(p->n_right, c = 0);
				p->n_op = p->n_op == EQ ? NE : EQ;
			}
			/* the low byte is enough */
			if (k > 0 && k < 128 && c >= 0 && c < 128 &&
			    (k & (k - 1)) != 0 && (l->n_left->n_op == TEMP ||
			    l->n_left->n_op == UMUL)) {
				l->n_type = l->n_left->n_type = UCHAR;
				l->n_right->n_type = p->n_right->n_type = UCHAR;
				break;
			}
		}
		/* x - 1 == 0 is x == 1, though it overflows */
		if (constant(p->n_right) && tlen(p->n_left) == 4) {
			c = 0;
			while ((l = unsum(p->n_left, &c)) != p->n_left)
				p->n_left = l;
			if (c)
				setlval(p->n_right,
				    (int)((unsigned)convalue(p->n_right) - c));
		}
		/* FALLTHROUGH */
	case LE:
	case LT:
	case GE:
	case GT:
	case ULE:
	case ULT:
	case UGE:
	case UGT:
		l = p->n_left;
		r = p->n_right;
		/* test bits of a byte as a byte */
		if (l->n_op == AND && l->n_left->n_op == SCONV &&
		    constant(l->n_right) && constant(r) && getlval(r) == 0 &&
		    (p->n_op == EQ || p->n_op == NE)) {
			t = l->n_left->n_left->n_type;
			if (t < CHAR || t > USHORT ||
			    !within(convalue(l->n_right), t))
				break;
			l->n_left = nfree(l->n_left);
			l->n_type = l->n_right->n_type = r->n_type = t;
			break;
		}
		/* compare bytes as bytes, without widening them */
		if (l->n_op != SCONV || tlen(l) != 4)
			break;
		t = l->n_left->n_type;
		if (t < CHAR || t > USHORT)
			break;
		if (constant(r)) {
			if (!within(convalue(r), t))
				break;
		} else if (r->n_op != SCONV || tlen(r) != 4 ||
		    r->n_left->n_type != t)
			break;
		if (ISUNSIGNED(t)) {
			if (p->n_op >= LE && p->n_op <= GT)
				p->n_op += ULE - LE;
		} else if (p->n_op >= ULE)
			break;
		p->n_left = nfree(l);
		if (r->n_op == SCONV)
			p->n_right = nfree(r);
		else
			r->n_type = t;
		break;

	case PLUS:
		if (tlen(p) != 4 || constant(p->n_right))
			break;
		/* p + (i + 1) * 4 is p + i * 4 + 4: a displacement */
		c = 0;
		l = p->n_left;
		if ((l->n_op == LS || l->n_op == MUL) && constant(l->n_right) &&
		    p->n_right->n_op != LS && p->n_right->n_op != MUL) {
			p->n_left = p->n_right;
			p->n_right = l;
		}
		r = p->n_right;
		if ((r->n_op == LS || r->n_op == MUL) && constant(r->n_right) &&
		    (r->n_type == INT || r->n_type == UNSIGNED)) {
			r->n_left = unsum(r->n_left, &c);
			k = convalue(r->n_right);
			c = r->n_op == LS ? (unsigned)c << k : (unsigned)c * k;
			/* and i * 12 is i * 3 * 4: an index */
			if (r->n_op == MUL && k > 0 && (k & 1) == 0) {
				for (t = 0; (k & 1) == 0 && t < 3; t++)
					k >>= 1;
				if (factor(NULL, k, MULSTEPS)) {
					setlval(r->n_right, k);
					p->n_right = mkbinode(LS, r,
					    mklnode(ICON, t, 0, INT),
					    r->n_type);
				}
			}
		} else
			p->n_right = unsum(r, &c);
		l = p->n_left;
		if (l->n_op == PLUS || l->n_op == MINUS)
			if (l->n_left->n_op != REG)
				p->n_left = unsum(l, &c);
		if (c) {
			p->n_left = mkbinode(PLUS, p->n_left, p->n_right,
			    p->n_type);
			p->n_right = mklnode(ICON, c, 0, INT);
		}
		break;
	}
}

/*
 * Is it an operand that an instruction can use where it is, in memory or
 * in a register?
 */
static int
direct(NODE *p)
{
	NODE *l;

	if (optype(p->n_op) == LTYPE)
		return 1;
	if (p->n_op != UMUL)
		return 0;
	l = p->n_left;
	if (l->n_op == PLUS && l->n_right->n_op == ICON)
		l = l->n_left;
	return optype(l->n_op) == LTYPE;
}

/*
 * The result of a sum or product replaces its left operand.  So if that is
 * a variable or a constant, and the right one is not, change them round:
 * then a + b * c needs neither a copy of a nor another register.  The
 * floating point unit has only four for doubles.  This must be done before
 * registers are assigned, so not in mycanon().
 */
static void
floatorder(NODE *p, void *arg)
{
	NODE *l = p->n_left;

	if ((p->n_op == PLUS || p->n_op == MUL) && ISFP(p->n_type) &&
	    direct(l) && !direct(p->n_right)) {
		p->n_left = p->n_right;
		p->n_right = l;
	}
}

/*
 * An argument is in memory already, and is loaded into a register at the
 * start.  If it is used so little that this doesn't pay, use it where it is:
 * once, or twice if a call comes before, for which the register must be
 * saved and restored.  That is for arguments that are never changed.
 */
struct arguse {
	NODE *home;		/* where it is, or NULL if it must stay */
	struct interpass *load;
	int uses, calls;
	int called;		/* CXPD wants it in memory */
};
static struct arguse *arguses;
static int firsttemp, lasttemp, inloop, ncalls;

static struct arguse *
arguse(NODE *p)
{
	return p->n_op == TEMP && regno(p) >= firsttemp &&
	    regno(p) < lasttemp && arguses[regno(p) - firsttemp].home ?
	    &arguses[regno(p) - firsttemp] : NULL;
}

static void
countuse(NODE *p, void *arg)
{
	struct arguse *a;
	int o = p->n_op;

	if ((a = arguse(p)) != NULL) {
		a->uses += inloop ? 10 : 1;
		a->calls = ncalls;
		if (tlen(p) != tlen(a->home) ||
		    ISFP(p->n_type) != ISFP(a->home->n_type))
			a->uses = 1000;
	}
	if (callop(o) && (a = arguse(p->n_left)) != NULL)
		a->called = 1;
	if ((o == ASSIGN || o == ADDROF || asgop(o)) &&
	    (a = arguse(p->n_left)) != NULL)
		a->uses = 1000;
}

static void
countall(NODE *p, void *arg)
{
	struct arguse *a;

	if ((a = arguse(p)) != NULL)
		a->uses = 1000;
}

static void
usehome(NODE *p, void *arg)
{
	struct arguse *a;
	TWORD t = p->n_type;
	NODE *q;

	if ((a = arguse(p)) != NULL) {
		q = tcopy(a->home);
		*p = *q;
		p->n_type = t;
		nfree(q);
	}
}

static void
countcall(NODE *p, void *arg)
{
	if (callop(p->n_op))
		ncalls++;
}

static void
argsathome(struct interpass *ipole)
{
	extern struct p2env p2env;
	struct interpass *ip, *first;
	struct arguse *a;
	NODE *p, *l;
	int lowlabel = p2env.ipp->ip_lblnum;
	int nlabels = p2env.epp->ip_lblnum - lowlabel;
	int *where, n, i;
	char *depth;

	firsttemp = p2env.ipp->ip_tmpnum;
	lasttemp = p2env.epp->ip_tmpnum;
	first = DLIST_NEXT(ipole, qelem);
	while (first != ipole && first->type != IP_DEFLAB)
		first = DLIST_NEXT(first, qelem);
	if (!xtemps || lasttemp == firsttemp || first == ipole)
		return;
	arguses = tmpcalloc((lasttemp - firsttemp) * sizeof(struct arguse));
	n = 0;
	for (ip = DLIST_NEXT(first, qelem); ip != ipole && ip->type == IP_NODE;
	    ip = DLIST_NEXT(ip, qelem)) {
		p = ip->ip_node;
		if (p->n_op != ASSIGN || p->n_left->n_op != TEMP)
			continue;
		l = p->n_right;
		if (l->n_op == UMUL && l->n_left->n_op == PLUS &&
		    l->n_left->n_right->n_op == ICON &&
		    l->n_left->n_right->n_name[0] == '\0')
			l = l->n_left->n_left;
		if ((l->n_op != REG || l == p->n_right) && l->n_op != OREG)
			continue;
		if (regno(l) != FPREG || tlen(p->n_left) != tlen(p->n_right) ||
		    regno(p->n_left) < firsttemp ||
		    regno(p->n_left) >= lasttemp)
			continue;
		a = &arguses[regno(p->n_left) - firsttemp];
		if (a->load) {		/* set twice */
			a->uses = 1000;
			continue;
		}
		a->home = p->n_right;
		a->load = ip;
		n++;
	}
	if (n == 0)
		return;

	/* a jump back makes a loop of what is between */
	where = tmpcalloc(nlabels * sizeof(int));
	n = 1;
	DLIST_FOREACH(ip, ipole, qelem) {
		n++;
		if (ip->type == IP_DEFLAB && ip->ip_lbl >= lowlabel &&
		    ip->ip_lbl < lowlabel + nlabels)
			where[ip->ip_lbl - lowlabel] = n;
	}
	depth = tmpcalloc(n + 2);
	n = 1;
	DLIST_FOREACH(ip, ipole, qelem) {
		n++;
		if (ip->type != IP_NODE)
			continue;
		p = ip->ip_node;
		if (p->n_op == GOTO)
			p = p->n_left;
		else if (p->n_op == CBRANCH)
			p = p->n_right;
		else
			continue;
		if (p->n_op != ICON || (i = getlval(p) - lowlabel) < 0 ||
		    i >= nlabels || where[i] == 0)
			continue;
		for (i = where[i]; i <= n; i++)
			depth[i] = 1;
	}

	n = 1;
	ncalls = 0;
	DLIST_FOREACH(ip, ipole, qelem) {
		n++;
		if (ip->type != IP_NODE)
			continue;
		inloop = depth[n];
		p = ip->ip_node;
		if (p->n_op == ASSIGN && (a = arguse(p->n_left)) != NULL &&
		    a->load == ip)
			continue;
		walkf(p, p->n_op == XASM ? countall : countuse, 0);
		walkf(p, countcall, 0);
	}
	for (i = 0; i < lasttemp - firsttemp; i++) {
		a = &arguses[i];
		if (a->load && a->uses >= (a->called ? 1000 :
		    a->calls ? 3 : 2))
			a->home = NULL;
		if (a->home)
			DLIST_REMOVE(a->load, qelem);
	}
	DLIST_FOREACH(ip, ipole, qelem)
		if (ip->type == IP_NODE)
			walkf(ip->ip_node, usehome, 0);
	for (i = 0; i < lasttemp - firsttemp; i++)
		if (arguses[i].home)
			tfree(arguses[i].load->ip_node);
}

/*
 * A call through a pointer relies on the function to keep R4 to R7.  Warn if
 * the address is taken of one that was declared not to.
 */
static void
warnaddress(NODE *p, int called)
{
#ifdef GCC_COMPAT
	struct attr *ap;
	char *s;

	if (p->n_op == ICON && !called && p->n_name[0] != '\0' &&
	    (ap = attr_find(p->n_ap, GCC_ATYP_NOSAVED)) != NULL &&
	    ap->sz > 0 && ap->iarg(0)) {
		for (s = p->n_name; *s == '_' || ISMARK(*s); s++)
			;
		werror("%s may change R4 to R7, so don't call it through a "
		    "pointer", s);
	}
	if (optype(p->n_op) == BITYPE)
		warnaddress(p->n_right, 0);
	if (optype(p->n_op) != LTYPE)
		warnaddress(p->n_left, callop(p->n_op));
#endif
}

void
myreader(struct interpass *ipole)
{
	struct interpass *ip;

	nnodes = strangers = movessp = 0;
	DLIST_FOREACH(ip, ipole, qelem) {
		if (ip->type == IP_ASM)
			nnodes += strlen(ip->ip_asm);
		if (ip->type != IP_NODE)
			continue;
		if (xkeepregs == 1) {
			lineno = ip->lineno;
			warnaddress(ip->ip_node, 0);
		}
		walkf(ip->ip_node, fixcalls, 0);
		walkf(ip->ip_node, floatorder, 0);
		walkf(ip->ip_node, improve, 0);
		fixaddrs(ip->ip_node, 0);
		walkf(ip->ip_node, countnode, 0);
	}
	faraway = nnodes > 32767 / NODEBYTES;
	argsathome(ipole);
	if (x2debug)
		printip(ipole);
}

void
mycanon(NODE *p)
{
	scaledsums(p, 0);
}

void
myoptim(struct interpass *ipole)
{
	struct interpass *ip;

	/* again, as statements were put together */
	DLIST_FOREACH(ip, ipole, qelem)
		if (ip->type == IP_NODE) {
			walkf(ip->ip_node, improve, 0);
			mycanon(ip->ip_node);
		}
}

void
rmove(int s, int d, TWORD t)
{
	if (ISPAIR(s)) {
		/* pairs never overlap partly */
		printf("	movd r%d,r%d\n", LOWREG(s), LOWREG(d));
		printf("	movd r%d,r%d\n", LOWREG(s)+1, LOWREG(d)+1);
	} else if (s >= F0 && s <= F6)
		printf("	mov%c %s,%s\n", t == FLOAT ? 'f' : 'l',
		    rnames[s], rnames[d]);
	else if (s == FPREG || s == STKREG)
		printf("	sprd %s,%s\n", rnames[s], rnames[d]);
	else
		printf("	movd %s,%s\n", rnames[s], rnames[d]);
}

/*
 * For class c, find worst-case displacement of the number of
 * registers in the array r[] indexed by class.
 */
int
COLORMAP(int c, int *r)
{
	switch (c) {
	case CLASSA:
		return r[CLASSA] + 2 * r[CLASSB] < 8;
	case CLASSB:
		return r[CLASSA] + r[CLASSB] < 4;
	case CLASSC:
		return r[CLASSC] < 4;
	}
	return 0;
}

/*
 * Return a class suitable for a specific type.
 */
int
gclass(TWORD t)
{
	return ISLL(t) ? CLASSB : ISFP(t) ? CLASSC : CLASSA;
}

static int
argsiz(NODE *p)
{
	return szty(p->n_type) * 4;
}

/*
 * Calculate argument sizes.
 */
void
lastcall(NODE *p)
{
	NODE *op = p;
	int size = 0;

	if (p->n_op == STCALL || p->n_op == USTCALL)
		size += 4;	/* where to put the struct */
	if (p->n_op == CALL || p->n_op == STCALL) {
		for (p = p->n_right; p->n_op == CM; p = p->n_left)
			size += argsiz(p->n_right);
		size += argsiz(p);
	}
	op->n_qual = size; /* XXX */
}

/*
 * Special shapes.
 */
int
special(NODE *p, int shape)
{
	NODE *l;

	switch (shape) {
	case SQUICK:
		return isquick(p) ? SRDIR : SRNOPE;
	case SFPREG:
		return p->n_op == REG && (p->n_rval == FPREG ||
		    p->n_rval == STKREG) ? SRDIR : SRNOPE;
	case SSPREG:
		return p->n_op == REG && p->n_rval == STKREG ? SRDIR : SRNOPE;
	case SDISP:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    notoff(0, 0, convalue(p), NULL) == 0 ? SRDIR : SRNOPE;
	case SNEAR:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    convalue(p) >= -8192 && convalue(p) < 8192 ?
		    SRDIR : SRNOPE;
	case SBIT:
	case SPOWER:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    bitnumber(convalue(p)) >= 0 &&
		    (shape == SBIT || convalue(p) > 1) ? SRDIR : SRNOPE;
	case SMASK:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    (convalue(p) == 255 || convalue(p) == 65535) ?
		    SRDIR : SRNOPE;
	case SLOW:
	case SCLEAR:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    ((shape == SLOW ? convalue(p) : ~convalue(p)) & ~65535)
		    == 0 ? SRDIR : SRNOPE;
	case SFACTOR:
		return p->n_op == ICON && p->n_name[0] == '\0' &&
		    factor(NULL, convalue(p), MULSTEPS) ? SRDIR : SRNOPE;
	case SADDRESS:
		l = p->n_left;
		if (p->n_op == ADDROF)
			return l->n_op == NAME && !ISMARK(l->n_name[0]) ?
			    SRDIR : SRNOPE;
		return (p->n_op == PLUS || p->n_op == MINUS) &&
		    tlen(p) == 4 && isreg(l) && tlen(l) == 4 &&
		    p->n_right->n_op == ICON &&
		    p->n_right->n_name[0] == '\0' &&
		    notoff(0, 0, getlval(p->n_right), NULL) == 0 ?
		    SRDIR : SRNOPE;
	case SMQUICK:
		if (p->n_op == ICON && p->n_name[0] == '\0' &&
		    getlval(p) >= -7 && getlval(p) <= 8)
			return SRDIR;
		break;
	}
	return SRNOPE;
}

/*
 * Target-dependent command-line options.
 */
void
mflags(char *str)
{
	fprintf(stderr, "unknown -m option '%s'\n", str);
	exit(1);
}

/*
 * Do something target-dependent for xasm arguments.
 */
int
myxasm(struct interpass *ip, NODE *p)
{
	int c = XASMVAL(xasmcode(p->n_name));

	if (c == 'f') {
		/* a floating point register, which the type tells */
		p->n_name = tmpstrdup(p->n_name);
		*strchr(p->n_name, c) = 'r';
	}
	return 0;
}
