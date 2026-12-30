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

#include "pass1.h"
#include "unicode.h"

/*
 * A call must know that its function removes the arguments itself, as those
 * of Panos do, or keeps no registers.  That is for calls by name, not through a pointer.
 * This comes before n_ap and sap are redefined below.
 */
#ifdef LANG_CXX
#define P1ND NODE
#endif
static void
markcallee(P1ND *p)
{
#ifdef GCC_COMPAT
	struct symtab *sp;

	if ((p->n_op != NAME && p->n_op != ICON) || (sp = p->n_sp) == NULL ||
	    !ISFTN(sp->stype))
		return;
	if (attr_find(sp->sap, GCC_ATYP_STDCALL))
		p->n_ap = attr_add(p->n_ap, attr_new(GCC_ATYP_STDCALL, 0));
	if (attr_find(sp->sap, GCC_ATYP_NOSAVED)) {
		/* and warnaddress() can tell that this was declared */
		struct attr *ap = attr_new(GCC_ATYP_NOSAVED, 1);

		ap->iarg(0) = 1;
		p->n_ap = attr_add(p->n_ap, ap);
#ifndef LANG_CXX
	    /*
	     * Without a prototype it may be anything, such as a function of
	     * Acorn's library, unless it is defined here.
	     */
	} else if (sp->sclass == EXTERN && (sp->sdf == NULL ||
	    sp->sdf->dlst == 0)) {
		p->n_ap = attr_add(p->n_ap, attr_new(GCC_ATYP_NOSAVED, 0));
#endif
	}
#endif
}

#ifndef LANG_CXX
/*
 * Whether a function was declared to keep no registers.
 */
static int
losesregs(struct symtab *sp)
{
#ifdef GCC_COMPAT
	return attr_find(sp->sap, GCC_ATYP_NOSAVED) != NULL;
#else
	return 0;
#endif
}

#define	NODE P1ND
#define	nfree p1nfree
#define	fwalk p1fwalk
#undef n_df
#define n_df pdf
#undef n_type
#define n_type ptype
#undef n_ap
#define n_ap pss
#undef n_qual
#define n_qual pqual
#define sap sss
#endif

/* this file contains code which is dependent on the target machine */

/*
 * The name of a function in the library, as a tree to call.
 */
NODE *
libfunc(char *name, TWORD t)
{
	extern int dimfuncnt;
	struct symtab *sp;
	int oblevel = blevel;

	blevel = 0;
	sp = lookup(addname(name), SNORMAL);
	blevel = oblevel;
	if (sp->sclass == SNULL) {
		sp->sclass = EXTERN;
		sp->stype = FTN|t;
		sp->sdf = permalloc(sizeof(union dimfun));
		dimfuncnt++;
		sp->sdf->dlst = 0;
	}
	return nametree(sp);
}

/*
 * The FPU traps infinities and NaNs, so with -xieee functions compare
 * floating point numbers: __unordcmp(l, r) is -1, 0 or 1, or 2 if either is
 * a NaN.  Its result is compared here, and not in pass 2, as a comparison
 * may be negated later, which is right only for integers.
 */
static NODE *
ieeecmp(NODE *p)
{
	NODE *f, *l, *r;
	TWORD t = INT;
	int o = p->n_op, n = 0;

	l = ccast(p->n_left, DOUBLE, 0, 0, 0);
	r = ccast(p->n_right, DOUBLE, 0, 0, 0);
	nfree(p);

	f = buildtree(CALL, libfunc("__unordcmp", INT), buildtree(CM, l, r));
	switch (o) {
	case GT:	/* 1 */
		o = EQ, n = 1;
		break;
	case GE:	/* 0 or 1 */
		o = LT, n = 2, t = UNSIGNED;
		break;
	}
	return buildtree(o, ccast(f, t, 0, 0, 0), xbcon(n, NULL, t));
}

/* clocal() is called to do local transformations on
 * an expression tree preparitory to its being
 * written out in intermediate code.
 *
 * the major essential job is rewriting the
 * automatic variables and arguments in terms of
 * REG and OREG nodes
 * conversion ops which are not necessary are also clobbered here
 * in addition, any special features (such as rewriting
 * exclusive or) are easily handled here as well
 */
NODE *
clocal(NODE *p)
{
	struct symtab *q;
	NODE *r, *l;

#ifdef PCC_DEBUG
	if (xdebug) {
		printf("clocal: %p\n", p);
		fwalk(p, eprint, 0);
	}
#endif
	switch (p->n_op) {
	case EQ:
	case NE:
	case LT:
	case LE:
	case GT:
	case GE:
		if (xieee && ISFTY(p->n_left->n_type))
			p = ieeecmp(p);
		break;

	case NAME:
		if ((q = p->n_sp) == NULL)
			return p; /* Nothing to care about */

		switch (q->sclass) {
		case PARAM:
		case AUTO:
			/* fake up a structure reference */
			r = block(REG, NIL, NIL, PTR+STRTY, 0, 0);
			slval(r, 0);
			r->n_rval = FPREG;
			p = stref(block(STREF, r, p, 0, 0, 0));
			break;

		case REGISTER:
			p->n_op = REG;
			slval(p, 0);
			p->n_rval = q->soffset;
			break;
		}
		break;

	case SCONV:
		l = p->n_left;

		if (p->n_type == l->n_type) {
			nfree(p);
			return l;
		}

		if (l->n_op == ICON && ISPTR(l->n_type)) {
			/* Do immediate cast here */
			/* Should be common code */
			q = l->n_sp;
			l->n_sp = NULL;
			l->n_type = UNSIGNED;
			if (concast(l, p->n_type) == 0)
				cerror("clocal");
			p = nfree(p);
			p->n_sp = q;
		}
		break;

	case PCONV: /* Remove what PCONVs we can. */
		l = p->n_left;
		if (l->n_op == SCONV)
			break;
		/* These need to keep the size of the struct */
		if (l->n_op == STCALL || l->n_op == USTCALL)
			break;

		if (l->n_op == ICON || (ISPTR(p->n_type) && ISPTR(l->n_type))) {
			l->n_type = p->n_type;
			l->n_qual = p->n_qual;
			l->n_df = p->n_df;
			l->n_ap = p->n_ap;
			nfree(p);
			p = l;
		}
		break;

	case FORCE:
		/* put return value in return reg */
		p->n_op = ASSIGN;
		p->n_right = p->n_left;
		p->n_left = block(REG, NIL, NIL, p->n_type, 0, 0);
		p->n_left->n_rval = RETREG(p->n_type);
		break;
	}
#ifdef PCC_DEBUG
	if (xdebug) {
		printf("clocal end: %p\n", p);
		fwalk(p, eprint, 0);
	}
#endif
	return p;
}

#define IALLOC(sz)	(isinlining ? permalloc(sz) : tmpalloc(sz))

/*
 * Make a symbol that prints as sp's name, marked as that of a function.
 */
static struct symtab *
ftnsym(struct symtab *sp)
{
	struct symtab *nsp;
	char *name = getexname(sp);
	size_t len = strlen(name) + 2;

	nsp = memset(IALLOC(sizeof(struct symtab)), 0, sizeof(struct symtab));
	nsp->sname = IALLOC(len);
	nsp->sname[0] = isnear(sp) ? NEARMARK : FTNMARK;
	strlcpy(nsp->sname+1, name, len-1);
#undef sap
	nsp->sap = attr_new(ATTR_SONAME, 1);
	nsp->sap->sarg(0) = nsp->sname;
#ifndef LANG_CXX
#define sap sss
#endif
	nsp->sclass = EXTERN;
	nsp->stype = INT;
	return nsp;
}

void
myp2tree(NODE *p)
{
	struct symtab *sp;

	if ((p->n_op == NAME || p->n_op == ICON) && (sp = p->n_sp) != NULL)
		extuse(sp);
	markcallee(p);
	if (p->n_op == ICON && (sp = p->n_sp) != NULL && ISFTN(sp->stype))
		p->n_sp = ftnsym(sp);

	if (p->n_op != FCON)
		return;

	sp = memset(IALLOC(sizeof(struct symtab)), 0, sizeof(struct symtab));
	sp->sclass = STATIC;
	sp->slevel = 1; /* fake numeric label */
	sp->soffset = getlab();
	sp->stype = p->n_type;
	sp->squal = (CON >> TSHIFT);

	locctr(DATA, sp);
	defloc(sp);
	inval(0, tsize(sp->stype, sp->sdf, sp->sap), p);

	p->n_op = NAME;
	slval(p, 0);
	p->n_sp = sp;
}

/*
 * Convert ADDROF NAME to ICON?
 */
int
andable(NODE *p)
{
	return 1;
}

/*
 * Return 1 if a variable of type type is OK to put in register.
 */
int
cisreg(TWORD t)
{
	return 1;
}

/*
 * Allocate off bits on the stack.  p is a tree that when evaluated
 * is the multiply count for off, t is a storeable node where to write
 * the allocated address.
 */
void
spalloc(NODE *t, NODE *p, OFFSZ off)
{
	NODE *sp;

	/* a number of whole words */
	p = buildtree(MUL, p, bcon(off/SZCHAR));
	p = buildtree(AND, buildtree(PLUS, p, bcon(3)), bcon(~3));

	/* sub the size from sp */
	sp = block(REG, NIL, NIL, p->n_type, 0, 0);
	slval(sp, 0);
	sp->n_rval = STKREG;
	ecomp(buildtree(MINUSEQ, sp, p));

	/* save the address of sp */
	sp = block(REG, NIL, NIL, PTR+INT, t->n_df, t->n_ap);
	slval(sp, 0);
	sp->n_rval = STKREG;
	t->n_type = sp->n_type;
	ecomp(buildtree(ASSIGN, t, sp));
}

/*
 * print out a constant node, may be associated with a label.
 * Do not free the node after use.
 * off is bit offset from the beginning of the aggregate
 * fsz is the number of bits this is referring to
 */
int
ninval(CONSZ off, int fsz, NODE *p)
{
	struct symtab *sp;
	CONSZ val;

	if (p->n_op == ICON && (sp = p->n_sp) != NULL) {
		extuse(sp);
		if (ISFTN(sp->stype)) {
			if (isnear(sp))
				cerror("address of %s", sp->sname);
#ifndef LANG_CXX
			if (xkeepregs == 1 && losesregs(sp))
				werror("%s may change R4 to R7, so don't call "
				    "it through a pointer", sp->sname);
#endif
			printf(PRTPREF "\t.descriptor %s\n", getexname(sp));
			return 1;
		}
	}
	switch (p->n_type) {
	case LONGLONG:
	case ULONGLONG:
		val = glval(p);
		printf(PRTPREF "\t.double %d,%d\n",
		    (int)val, (int)(val >> 32));
		return 1;
	}
	return 0;
}

/*
 * Print a string, with its terminating zero.
 */
void
instring(struct symtab *sp)
{
	char *s = sp->sname;
	TWORD t = BTYPE(sp->stype);
	int c, col = 0;

	locctr(STRNG, sp);
	defloc(sp);

	do {
		if (*s == 0)
			c = 0;
#ifndef LANG_CXX
		else if (t != CHAR && t != UCHAR)
			c = u82cp(&s);
#endif
		else if (*s == '\\')
			c = esccon(&s) & 0377;
		else
			c = *s++ & 0377;
		if (col == 0)
			printf(PRTPREF "%s ", astypnames[t]);
		printf("%s%d", col ? "," : "", c);
		col = (col + 1) & 15;
		if (col == 0)
			printf("\n");
	} while (c != 0 || *s != 0);
	if (col)
		printf("\n");
}

/*
 * Make a name look like an external name in the local machine.
 * Without a prefix, names such as sp and mod would be taken for registers.
 */
char *
exname(char *p)
{
#define NCHNAM	256
	static char text[NCHNAM+1];

	if (p == NULL)
		return "";
	text[0] = '_';
	strlcpy(text+1, p, NCHNAM);
	return text;
}

/*
 * map types which are not defined on the local machine
 */
TWORD
ctype(TWORD type)
{
	switch (BTYPE(type)) {
	case LONG:
		MODTYPE(type,INT);
		break;
	case ULONG:
		MODTYPE(type,UNSIGNED);
		break;
	case LDOUBLE:
		MODTYPE(type,DOUBLE);
		break;
	}
	return type;
}

void
calldec(NODE *p, NODE *q)
{
}

void
extdec(struct symtab *q)
{
}

/*
 * Define a zeroed variable.  There is no use in making it common, as the
 * linker keeps those names apart from the names of symbols.
 */
void
defzero(struct symtab *sp)
{
	int off;

	off = (tsize(sp->stype, sp->sdf, sp->sap) + SZCHAR - 1) / SZCHAR;
	if (sp->sclass == EXTERN)
		sp->sclass = EXTDEF;	/* a tentative definition */
	locctr(DATA, sp);
	defloc(sp);
	printf(PRTPREF "\t.blkb %d\n", off);
}

/*
 * Give target the opportunity of handling pragmas.
 */
int
mypragma(char *str)
{
	return 0;
}

/*
 * Called when a identifier has been declared.
 */
void
fixdef(struct symtab *sp)
{
}

void
pass1_lastchance(struct interpass *ip)
{
}
