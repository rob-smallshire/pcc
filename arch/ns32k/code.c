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

# include "pass1.h"

#ifndef LANG_CXX
/*
 * Whether a function has an attribute that needs the usual call.
 * This comes before sap is redefined below.
 */
static int
farattr(struct symtab *sp)
{
#ifdef GCC_COMPAT
	return attr_find(sp->sap, GCC_ATYP_STDCALL) != NULL ||
	    attr_find(sp->sap, GCC_ATYP_NOSAVED) != NULL ||
	    attr_find(sp->sap, GCC_ATYP_CONSTRUCTOR) != NULL ||
	    attr_find(sp->sap, GCC_ATYP_DESTRUCTOR) != NULL;
#else
	return 0;
#endif
}

#define NODE P1ND
#define talloc p1alloc
#define tfree p1tfree
#undef n_type
#define n_type ptype
#undef n_df
#define n_df pdf
#undef n_ap
#define n_ap pss
#define sap sss
#endif

/*
 * External symbols.  The assembler needs to be told which names are
 * imported, but a name declared extern may turn out to be defined later
 * in the file, so the imports are written at the end.
 */
struct extsym {
	struct extsym *next;
	char *asmname;		/* as used in the assembler source */
	char *extname;		/* as the linker sees it */
	int flags;
#define EXTUSED	1
#define EXTFTN	2
#define EXTHERE	4		/* defined in this file */
};
static struct extsym *extsyms;

static struct extsym *
extsym(struct symtab *sp)
{
	struct extsym *ep;
	char *name = getexname(sp);

	for (ep = extsyms; ep; ep = ep->next)
		if (strcmp(ep->asmname, name) == 0)
			return ep;
	ep = permalloc(sizeof(struct extsym));
	ep->asmname = name;
	ep->extname = name[0] == '_' ? name+1 : name;
	ep->flags = 0;
	ep->next = extsyms;
	return extsyms = ep;
}

/*
 * Note that sp is referenced.
 */
void
extuse(struct symtab *sp)
{
	if (sp->sclass != EXTERN && sp->sclass != EXTDEF)
		return;
	extsym(sp)->flags |= EXTUSED | (ISFTN(sp->stype) ? EXTFTN : 0);
}

#ifndef LANG_CXX
/*
 * Look for names in the source that aren't followed by a parenthesis, before
 * it is compiled.  Of the names of functions these are the ones whose
 * address may be taken.  There are three bits for each of so many hash values, so
 * other names may be taken for them, which does no harm.
 */
#define	NAMEBITS	32768
#define	NAMEHASHES	3
static unsigned char *namebits;

/*
 * Mark the name with the hash h, or tell whether it has all of its marks.
 */
static int
marked(unsigned int h, int mark)
{
	int i;

	for (i = 0; i < NAMEHASHES; i++, h = h / 32768 + h * 31 + 1)
		if (mark)
			namebits[h % NAMEBITS / 8] |= 1 << h % 8;
		else if ((namebits[h % NAMEBITS / 8] & 1 << h % 8) == 0)
			return 0;
	return 1;
}

/*
 * Small static functions, by the hashes of their names, are taken for inline
 * ones: a call costs as much as some 15 instructions.  And so are larger ones
 * that are called at one place only.  But a function that is called often would
 * make its callers large, and pcc1 run out of memory on Panos.
 */
#define	SMALLBODY	40	/* tokens */
#define	TINYBODY	12	/* no larger than a call */
#define	ALLBODIES	200	/* of one function, at all its calls */
#define	ONCEBODY	120	/* of one that is called once */
#define	USEHASH		4096	/* a power of two */
#define	MAXSMALL	1000	/* functions */
static unsigned int *smallftn;
static int nsmall;

static void
addsmall(unsigned int h)
{
	if (nsmall % 32 == 0)
		smallftn = xrealloc(smallftn,
		    (nsmall + 32) * sizeof(unsigned int));
	smallftn[nsmall++] = h;
}

/*
 * What keeps a function from being inline, in its declaration or its body.
 */
static int
notsmall(char *s)
{
	static char *words[] = { "inline", "__inline", "__inline__",
	    "__attribute__", "__attribute", "asm", "__asm", "__asm__", "goto",
	    "switch", "setjmp", "_setjmp", "volatile", "__volatile__",
	    "__label__", NULL };
	int i;

	for (i = 0; words[i]; i++)
		if (strcmp(words[i], s) == 0)
			return 1;
	return 0;
}

void
target_prescan(void)
{
	FILE *fp = stdin;
	unsigned int h, name = 0;	/* of the function */
	int c, n, quote = 0, braces = 0, parens = 0, isstatic = 0, big = 0;
	int tokens = 0, i;
	char word[16];
	unsigned char *uses, *size;

	if (fseek(fp, 0L, SEEK_SET) != 0)
		return;		/* not a file */
	namebits = xcalloc(NAMEBITS/8, 1);
	uses = xcalloc(USEHASH, 1);
	size = xcalloc(MAXSMALL, 1);
	c = getc(fp);
	while (c != EOF) {
		if (c >= '0' && c <= '9') {
			while ((c >= '0' && c <= '9') || c == '_' ||
			    ((c | 32) >= 'a' && (c | 32) <= 'z'))
				c = getc(fp);
			tokens++;
			continue;
		}
		if (c != '_' && ((c | 32) < 'a' || (c | 32) > 'z')) {
			if (c <= ' ')
				;
			else if (c == '\\')
				(void)getc(fp);
			else if (quote) {
				if (c == quote)
					quote = 0;
			} else if (c == '"' || c == '\'')
				quote = c, tokens++;
			else if (c == '#') {	/* the name of a file */
				while ((c = getc(fp)) != '\n' && c != EOF)
					;
				continue;
			} else if (c == '(')
				parens++, tokens++;
			else if (c == ')')
				parens--;
			else if (c == '{') {
				if (braces++ == 0)
					tokens = 0;
			} else if ((c == '}' && --braces == 0) ||
			    (c == ';' && braces == 0)) {
				if (c == '}' && name && isstatic && !big &&
				    tokens <= ONCEBODY && nsmall < MAXSMALL) {
					size[nsmall] = tokens;
					addsmall(name);
				}
				name = isstatic = big = parens = 0;
			} else if (c == '=' && braces == 0)
				big = 1;	/* not a function */
			else
				tokens++;
			c = getc(fp);
			continue;
		}
		for (h = n = 0; (c >= '0' && c <= '9') || c == '_' ||
		    ((c | 32) >= 'a' && (c | 32) <= 'z'); c = getc(fp)) {
			h = h * 33 + c;
			if (n < (int)sizeof(word) - 1)
				word[n++] = c;
		}
		word[n] = 0;
		while (c == ' ' || c == '\t' || c == '\n' || c == '\r')
			c = getc(fp);
		if (c != '(')
			marked(h, 1);
		if (quote)
			continue;
		if (braces && uses[h & (USEHASH-1)] < 255)
			uses[h & (USEHASH-1)]++;
		tokens++;
		if (strcmp(word, "static") == 0) {
			if (braces)
				big = 1;
			else
				isstatic = 1;
		} else if (notsmall(word))
			big = 1;
		else if (c == '(' && braces == 0 && parens == 0 && name == 0)
			name = h;
	}
	for (i = n = 0; i < nsmall; i++) {
		c = uses[smallftn[i] & (USEHASH-1)];
		if (size[i] <= TINYBODY ||
		    (size[i] <= SMALLBODY && size[i] * c <= ALLBODIES) ||
		    (c < 2 && !marked(smallftn[i], 0)))
			smallftn[n++] = smallftn[i];
	}
	nsmall = n;
	free(uses);
	free(size);
	clearerr(fp);
	rewind(fp);
}

/*
 * Whether to take the function for an inline one.
 */
int
autoinline(struct symtab *sp)
{
	unsigned int h = 0;
	char *s;
	int i;

	if (!xinline || !xtemps || sp->slevel != 0 ||
	    (sp->sclass != STATIC && sp->sclass != USTATIC))
		return 0;
	for (s = sp->sname; *s; s++)
		h = h * 33 + (*s & 255);
	for (i = 0; i < nsmall; i++)
		if (smallftn[i] == h)
			return 1;
	return 0;
}

/*
 * Whether the function sp is called with BSR.  Once told it must stay so.
 * One that was called before its declaration was called with CXP.
 */
int
isnear(struct symtab *sp)
{
	unsigned int h = 0;
	char *s;

	if ((sp->sflags & (STARGET1|STARGET2)) == 0) {
		for (s = sp->sname; *s; s++)
			h = h * 33 + (*s & 255);
		sp->sflags |= namebits != NULL &&
		    (sp->sclass == STATIC || sp->sclass == USTATIC) &&
		    sp->slevel == 0 && ISFTN(sp->stype) && sp->sdf != NULL &&
		    sp->sdf->dlst != 0 && pr_argwords(sp->sdf->dlst) >= 0 &&
		    !marked(h, 0) && !hiddenftn(sp->sname, 0) &&
		    !farattr(sp) && sp->sname[0] != 0 ? STARGET1 : STARGET2;
	}
	return (sp->sflags & STARGET1) != 0;
}

int
nearflags(struct symtab *sp)
{
	int words;

	if (!isnear(sp))
		return 0;
	words = pr_argwords(sp->sdf->dlst);
	if (sp->stype == STRTY+FTN || sp->stype == UNIONTY+FTN)
		words++;
	return IF_NEAR | words << 9;
}
#endif

/*
 * Print out assembler segment name.
 * Constant data may hold addresses, which are not allowed in the shared
 * code area, so only code and strings go there.
 */
void
setseg(int seg, char *name)
{
	switch (seg) {
	case PROG:
	case STRNG:
		name = ".program";
		break;
	case NMSEG:
		name = cftnsp ? ".program" : ".static";
		break;
	default:
		name = ".static";
		break;
	}
	printf(PRTPREF "\t%s\n", name);
}

/*
 * Set alignment.
 */
void
defalign(int n)
{
	n /= SZCHAR;
	if (n > 1)
		printf(PRTPREF "\t.align %d\n", n);
}

/*
 * Define everything needed to print out some data (or text).
 * This means segment, alignment, visibility, etc.
 */
void
defloc(struct symtab *sp)
{
	struct extsym *ep;

	if (sp->slevel != 0) {
		printf(PRTPREF LABFMT ":\n", sp->soffset);
		return;
	}
	ep = extsym(sp);
	ep->flags |= EXTHERE;
	if (sp->sclass == EXTDEF)
		printf(PRTPREF "\t.export%s %s = '%s'\n",
		    ISFTN(sp->stype) ? "p" : "", ep->asmname, ep->extname);
	printf(PRTPREF "%s:\n", ep->asmname);
}

/*
 * A function returning a struct has the address to store it at as a
 * hidden first argument.
 */
static int sttemp;

/*
 * code for the end of a function
 * deals with struct return here
 * The return value is in (or pointed to by) RETREG.
 */
void
efcode(void)
{
	NODE *p, *q;

	if (cftnsp->stype != STRTY+FTN && cftnsp->stype != UNIONTY+FTN)
		return;
	/* copy the struct that R0 points at to where the caller wants it */
	p = buildtree(UMUL, tempnode(sttemp, INCREF(STRTY),
	    cftnsp->sdf, cftnsp->sap), NIL);
	q = block(REG, 0, 0, INCREF(STRTY), cftnsp->sdf, cftnsp->sap);
	regno(q) = R0;
	q = buildtree(UMUL, q, NIL);
	ecomp(buildtree(ASSIGN, p, q));
}

NODE *libfunc(char *, TWORD);	/* in local.c */

/*
 * code for the beginning of a function; s is an array of
 * indices in symtab for the arguments; cnt is the number
 */
void
bfcode(struct symtab **s, int cnt)
{
	struct symtab *sp2;
	NODE *n, *p;
	int i, first = isnear(cftnsp) ? NEARARGINIT : ARGINIT, off = first;

	/*
	 * Tell the library that infinities are welcome.  Its own main()
	 * calls a program's by the name of ansi_main() on Panos.
	 */
	if (xieee && (strcmp(cftnsp->sname, "main") == 0 ||
	    strcmp(cftnsp->sname, "ansi_main") == 0))
		ecomp(buildtree(UCALL, libfunc("__ieee_start", VOID), NIL));

	if (cftnsp->stype == STRTY+FTN || cftnsp->stype == UNIONTY+FTN)
		off += SZPOINT(0);

	/*
	 * Every argument takes a number of whole words.  Acorn's C passes
	 * the address of a struct, which the called function copies.
	 */
	for (i = 0; i < cnt; i++) {
		s[i]->soffset = off;
		if (s[i]->stype == STRTY || s[i]->stype == UNIONTY)
			off += SZPOINT(0);
		else
			off += (tsize(s[i]->stype, s[i]->sdf, s[i]->sap) +
			    SZINT - 1) / SZINT * SZINT;
	}

	if (cftnsp->stype == STRTY+FTN || cftnsp->stype == UNIONTY+FTN) {
		n = tempnode(0, INCREF(CHAR), 0, 0);
		p = block(REG, NIL, NIL, INCREF(INCREF(CHAR)), 0, 0);
		regno(p) = FPREG;
		p = block(PLUS, p, bcon(first/SZCHAR),
		    INCREF(INCREF(CHAR)), 0, 0);
		p = block(UMUL, p, NIL, INCREF(CHAR), 0, 0);
		sttemp = regno(n);
		ecomp(buildtree(ASSIGN, n, p));
	}

	for (i = 0; i < cnt; i++) {
		sp2 = s[i];
		if (sp2->stype != STRTY && sp2->stype != UNIONTY)
			continue;
		p = block(REG, NIL, NIL, INCREF(INCREF(sp2->stype)),
		    sp2->sdf, sp2->sap);
		regno(p) = FPREG;
		p = block(PLUS, p, bcon(sp2->soffset/SZCHAR),
		    INCREF(INCREF(sp2->stype)), sp2->sdf, sp2->sap);
		p = buildtree(UMUL, buildtree(UMUL, p, NIL), NIL);
		sp2->sclass = AUTO;
		sp2->soffset = NOOFFSET;
		oalloc(sp2, &autooff);
		ecomp(buildtree(ASSIGN, nametree(sp2), p));
	}

	if (xtemps == 0)
		return;

	/* put arguments in temporaries */
	for (i = 0; i < cnt; i++) {
		if (s[i]->stype == STRTY || s[i]->stype == UNIONTY ||
		    cisreg(s[i]->stype) == 0)
			continue;
		if (cqual(s[i]->stype, s[i]->squal) & VOL)
			continue;
		sp2 = s[i];
		n = tempnode(0, s[i]->stype, s[i]->sdf, s[i]->sap);
		n = buildtree(ASSIGN, n, nametree(sp2));
		s[i]->soffset = regno(n->n_left);
		s[i]->sflags |= STNODE;
		ecomp(n);
	}
}

/* called just before final exit */
/* flag is 1 if errors, 0 if none */
void
ejobcode(int flag)
{
	struct extsym *ep;

	if (flag)
		return;
	for (ep = extsyms; ep; ep = ep->next) {
		if ((ep->flags & (EXTUSED|EXTHERE)) != EXTUSED)
			continue;
		printf(PRTPREF "\t.import%s %s = '%s'\n",
		    ep->flags & EXTFTN ? "p" : "", ep->asmname, ep->extname);
	}
}

void
bjobcode(void)
{
	extern char *asspace;

	/* Set correct names for our types */
	astypnames[SHORT] = astypnames[USHORT] = "\t.word";
	astypnames[INT] = astypnames[UNSIGNED] = "\t.double";
	astypnames[LONG] = astypnames[ULONG] = "\t.double";
	asspace = "\t.blkb";
}

static NODE *
funarg(NODE *p)
{
	if (p->n_op == STARG) {
		/* already has the address below it */
		p->n_op = FUNARG;
		p->n_type = p->n_left->n_type;
		p->n_df = p->n_left->n_df;
		p->n_ap = p->n_left->n_ap;
		return p;
	}
	p = intprom(p);
	return block(FUNARG, p, NIL, p->n_type, p->n_df, p->n_ap);
}

/*
 * Called with a function call with arguments as argument.
 * This is done early in buildtree() and only done once.
 * Returns p.
 */
NODE *
funcode(NODE *p)
{
	NODE *r, *l;

	/* Add FUNARG, also to structs, which are passed by address */
	for (r = p->n_right; r->n_op == CM; r = r->n_left)
		r->n_right = funarg(r->n_right);
	if (r == p->n_right)
		p->n_right = funarg(r);
	else {
		for (l = p->n_right; l->n_left != r; l = l->n_left)
			;
		l->n_left = funarg(r);
	}
	return p;
}

/* fix up type of field p */
void
fldty(struct symtab *p)
{
}

/*
 * Switches.  Cases that are close together use a table, which pass 2 makes
 * from a SWITCH node.  Others are divided in two until they are close or
 * few enough to compare with each.
 */
#define	SW_FEW		4	/* compare with each */
#define	SW_SPARSE	3	/* at most so many table entries for a case */

/*
 * The labels as a balanced tree, as pass 1 and pass 2 are recursive and
 * have little stack on the machine itself.
 */
static NODE *
swlist(struct swents **p, int n, CONSZ min)
{
	NODE *q;

	if (n > 1)
		return block(CM, swlist(p, n/2, min),
		    swlist(p + n/2, n - n/2, min), INT, 0, 0);
	q = bcon((int)(p[0]->sval - min));
	q->n_op = SWCASE;
	regno(q) = p[0]->slab;
	return q;
}

static void
swjump(int op, int num, TWORD type, CONSZ val, int lab)
{
	NODE *q = xbcon(val, NULL, type);

	cbranch(buildtree(op, tempnode(num, type, 0, 0), q), bcon(lab));
}

static void
swpart(int num, TWORD type, struct swents **p, int n, int deflab)
{
	NODE *q, *r;
	CONSZ min, range, gap;
	int i, mid, lab;

	if (n <= SW_FEW) {
		for (i = 0; i < n; i++)
			swjump(EQ, num, type, p[i]->sval, p[i]->slab);
		branch(deflab);
		return;
	}

	min = p[0]->sval;
	range = p[n-1]->sval - min;
	if (range < (CONSZ)n * SW_SPARSE) {
		/* no need to subtract a little */
		if (min > 0 && p[n-1]->sval < (CONSZ)n * SW_SPARSE) {
			range += min;
			min = 0;
		}
		if (min != 0 || type != UNSIGNED) {
			r = tempnode(0, UNSIGNED, 0, 0);
			q = cast(tempnode(num, type, 0, 0), UNSIGNED, 0);
			if (min != 0)
				q = buildtree(MINUS, q,
				    xbcon((unsigned)min, NULL, UNSIGNED));
			num = regno(r);
			ecomp(buildtree(ASSIGN, r, q));
		}
		swjump(GT, num, UNSIGNED, range, deflab);

		/* The first label is for the numbers without a case */
		q = bcon(0);
		q->n_op = SWCASE;
		regno(q) = deflab;
		q = block(CM, q, swlist(p, n, min), INT, 0, 0);
		ecomp(block(SWITCH, tempnode(num, UNSIGNED, 0, 0), q,
		    INT, 0, 0));
		return;
	}

	/* Divide at the largest gap near the middle */
	mid = n/2;
	gap = 0;
	for (i = n/4 + 1; i <= n - n/4 - 1; i++)
		if (p[i]->sval - p[i-1]->sval > gap) {
			gap = p[i]->sval - p[i-1]->sval;
			mid = i;
		}
	lab = getlab();
	swjump(GE, num, type, p[mid]->sval, lab);
	swpart(num, type, p, mid, deflab);
	plabel(lab);
	reached = 1;
	swpart(num, type, p + mid, n - mid, deflab);
}

int
mygenswitch(int num, TWORD type, struct swents **p, int n)
{
	struct swents *w;
	int i, j, deflab;

	if ((type != INT && type != UNSIGNED) || n <= SW_FEW)
		return 0;

	/*
	 * Negative numbers may still be so when the type is unsigned, and
	 * then come last.
	 */
	if (type == UNSIGNED)
		for (i = 1; i <= n; i++) {
			w = p[i];
			w->sval = (unsigned)w->sval;
			for (j = i; j > 1 && p[j-1]->sval > w->sval; j--)
				p[j] = p[j-1];
			p[j] = w;
		}

	deflab = p[0]->slab > 0 ? p[0]->slab : getlab();
	swpart(num, type, p + 1, n, deflab);
	if (p[0]->slab <= 0)
		plabel(deflab);
	return 1;
}

/*
 * Follow nframes saved frame pointers.
 */
static NODE *
frameptr(NODE *a)
{
	int nframes = (int)glval(a);
	NODE *f;

	tfree(a);
	f = block(REG, NIL, NIL, PTR+VOID, 0, 0);
	regno(f) = FPREG;
	while (nframes--)
		f = block(UMUL, f, NIL, PTR+VOID, 0, 0);
	return f;
}

/*
 * Return address, as given by a.
 */
NODE *
builtin_return_address(const struct bitable *bt, NODE *a)
{
	NODE *f;

	f = block(PLUS, frameptr(a), bcon(4), INCREF(PTR+VOID), 0, 0);
	return buildtree(UMUL, f, NIL);
}

/*
 * Return frame as given by a.
 */
NODE *
builtin_frame_address(const struct bitable *bt, NODE *a)
{
	return frameptr(a);
}

/*
 * Return "canonical frame address".
 */
NODE *
builtin_cfa(const struct bitable *bt, NODE *a)
{
	NODE *f;

	f = block(REG, NIL, NIL, PTR+VOID, 0, 0);
	regno(f) = FPREG;
	return block(PLUS, f, bcon((isnear(cftnsp) ? NEARARGINIT : ARGINIT) /
	    SZCHAR), INCREF(PTR+VOID), 0, 0);
}
