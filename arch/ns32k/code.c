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

	/* and return its address */
	p = block(REG, NIL, NIL, INCREF(CHAR), 0, 0);
	regno(p) = R0;
	q = tempnode(sttemp, INCREF(CHAR), 0, 0);
	ecomp(buildtree(ASSIGN, p, q));
}

/*
 * code for the beginning of a function; s is an array of
 * indices in symtab for the arguments; cnt is the number
 */
void
bfcode(struct symtab **s, int cnt)
{
	struct symtab *sp2;
	NODE *n, *p;
	int i, off = ARGINIT;

	if (cftnsp->stype == STRTY+FTN || cftnsp->stype == UNIONTY+FTN)
		off += SZPOINT(0);

	/*
	 * Every argument takes a number of whole words.  The common code
	 * would pack small structs.
	 */
	for (i = 0; i < cnt; i++) {
		s[i]->soffset = off;
		off += (tsize(s[i]->stype, s[i]->sdf, s[i]->sap) +
		    SZINT - 1) / SZINT * SZINT;
	}

	if (cftnsp->stype == STRTY+FTN || cftnsp->stype == UNIONTY+FTN) {
		n = tempnode(0, INCREF(CHAR), 0, 0);
		p = block(REG, NIL, NIL, INCREF(INCREF(CHAR)), 0, 0);
		regno(p) = FPREG;
		p = block(PLUS, p, bcon(ARGINIT/SZCHAR),
		    INCREF(INCREF(CHAR)), 0, 0);
		p = block(UMUL, p, NIL, INCREF(CHAR), 0, 0);
		sttemp = regno(n);
		ecomp(buildtree(ASSIGN, n, p));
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

/*
 * Called with a function call with arguments as argument.
 * This is done early in buildtree() and only done once.
 * Returns p.
 */
NODE *
funcode(NODE *p)
{
	NODE *r, *l;

	/* Fix function call arguments: just add funarg */
	for (r = p->n_right; r->n_op == CM; r = r->n_left) {
		if (r->n_right->n_op != STARG) {
			r->n_right = intprom(r->n_right);
			r->n_right = block(FUNARG, r->n_right, NIL,
			    r->n_right->n_type, r->n_right->n_df,
			    r->n_right->n_ap);
		}
	}
	if (r->n_op != STARG) {
		l = talloc();
		*l = *r;
		r->n_op = FUNARG;
		r->n_left = l;
		r->n_left = intprom(r->n_left);
		r->n_type = r->n_left->n_type;
	}
	return p;
}

/* fix up type of field p */
void
fldty(struct symtab *p)
{
}

/*
 * Let the common code generate switches.  XXX - use CASEi.
 */
int
mygenswitch(int num, TWORD type, struct swents **p, int n)
{
	return 0;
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
	return block(PLUS, f, bcon(ARGINIT/SZCHAR), INCREF(PTR+VOID), 0, 0);
}
