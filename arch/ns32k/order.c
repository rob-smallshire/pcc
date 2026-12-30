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

#include <string.h>

/*
 * Is it legal to make an OREG or NAME entry which has an offset of off,
 * (from a register of r), if the resulting thing had type t?
 */
int
notoff(TWORD t, int r, CONSZ off, char *cp)
{
	/* A symbol already uses the addressing mode; it can't be a base too */
	if (cp && cp[0])
		return 1;
	/* Displacements have 30 bits */
	return off < -(1LL << 29) || off >= (1LL << 29);
}

/*
 * If p is an index that the scaled index mode can use, i.e. x << 1, 2 or 3,
 * return the shift.  Otherwise 0.
 */
static int
scaled(NODE *p)
{
	CONSZ sh;

	if (p->n_op != LS || p->n_right->n_op != ICON ||
	    p->n_right->n_name[0] != '\0')
		return 0;
	if (tlen(p->n_left) != 4)
		return 0;
	sh = getlval(p->n_right);
	return sh >= 1 && sh <= 3 ? (int)sh : 0;
}

/*
 * The parts of an address with an index: disp(Rn)[Rm:size], or
 * symbol[Rm:size].  The displacement may be outside the sum, or added to
 * the base.
 */
struct address {
	NODE *base, *index;
	int shift;
	CONSZ disp;
};

static NODE *
strip(NODE *p, struct address *a)
{
	if ((p->n_op == PLUS || p->n_op == MINUS) &&
	    p->n_right->n_op == ICON && p->n_right->n_name[0] == '\0') {
		if (p->n_op == PLUS)
			a->disp += getlval(p->n_right);
		else
			a->disp -= getlval(p->n_right);
		return p->n_left;
	}
	return p;
}

static int
issymbol(NODE *p)
{
	return p->n_op == ADDROF && p->n_left->n_op == NAME;
}

static int
indexed(NODE *p, struct address *a)
{
	NODE *l, *r;

	a->disp = 0;
	p = strip(p, a);
	if (p->n_op != PLUS || p->n_right->n_op == ICON)
		return 0;
	l = p->n_left;
	r = p->n_right;
	if (scaled(l) || (issymbol(r) && !scaled(r)))
		l = r, r = p->n_left;
	if (tlen(l) != 4 || tlen(r) != 4)
		return 0;
	if ((a->shift = scaled(r)) != 0)
		r = r->n_left;
	l = strip(l, a);
	if (isreg(r) && r->n_op == REG && regno(r) >= FP)
		return 0;
	if (issymbol(l) && ISMARK(l->n_left->n_name[0]))
		return 0;
	a->disp = (int)a->disp;
	if (notoff(0, 0, a->disp, NULL))
		return 0;
	a->base = l;
	a->index = r;
	return 1;
}

/*
 * A sum with a scaled index that isn't used as an address: make it the
 * address of such an operand, for ADDR.
 */
void
scaledsums(NODE *p, int isaddress)
{
	struct address a;
	NODE *l;
	int o = p->n_op;

	if (o == XASM || o == XARG)
		return;
	if (o == PLUS && indexed(p, &a) && (isaddress || a.shift)) {
		if (!isaddress) {
			l = talloc();
			*l = *p;
			p->n_op = ADDROF;
			p->n_name = "";
			p->n_rval = 0;
			setlval(p, 0);
			p->n_left = mkunode(UMUL, l, 0, INT);
		}
		scaledsums(a.base, 0);
		scaledsums(a.index, 0);
		return;
	}
	if (optype(o) == BITYPE)
		scaledsums(p->n_right, 0);
	if (optype(o) != LTYPE)
		scaledsums(p->n_left, o == UMUL);
}

/*
 * A pointer in the frame, which can be followed without loading it.
 */
static int
inframe(NODE *p)
{
	return p->n_op == OREG && !R2TEST(p->n_rval) && p->n_rval == FPREG &&
	    p->n_name[0] == '\0' && tlen(p) == 4 && p->n_type != FLOAT &&
	    VIAOK(getlval(p));
}

/*
 * Turn a UMUL-referenced node into OREG: disp(Rn), or one with an index.
 */
void
offstar(NODE *p, int shape)
{
	struct address a;
	NODE *l, *r;

#ifdef PCC_DEBUG
	if (x2debug) {
		printf("offstar(%p)\n", p);
		fwalk(p, e2print, 0);
	}
#endif

	if (isreg(p))
		return; /* Is already OREG */

	if (indexed(p, &a)) {
		if (isreg(a.base) == 0 && !issymbol(a.base) &&
		    !inframe(a.base))
			(void)geninsn(a.base, INAREG);
		if (isreg(a.index) == 0)
			(void)geninsn(a.index, INAREG);
		/* Converted in myormake() */
		return;
	}
	if (p->n_op == PLUS || p->n_op == MINUS) {
		l = p->n_left;
		r = p->n_right;
		if (r->n_op == ICON &&
		    notoff(0, 0, getlval(r), r->n_name) == 0) {
			if (isreg(l) == 0)
				(void)geninsn(l, INAREG);
			/* Converted in ormake() */
			return;
		}
	}
	(void)geninsn(p, INAREG);
}

/*
 * Do the actual conversion of offstar-found OREGs into real OREGs.
 * A symbol with an index has the frame pointer as its base, see adrput().
 */
void
myormake(NODE *q)
{
	struct address a;
	NODE *p = q->n_left;
	char *name = "";
	int base = FPREG, via = 0;

	if (x2debug)
		printf("myormake(%p)\n", q);

	if (indexed(p, &a) == 0) {
		a.disp = 0;
		if (!inframe(p = strip(p, &a)) ||
		    notoff(0, 0, a.disp, NULL))
			return;
		via = getlval(p);
		p = q->n_left;
		q->n_op = OREG;
		setlval(q, a.disp);
		q->n_name = name;
		q->n_rval = R2PACK(FPREG, FPREG, 0) + VIAPACK(via);
		tfree(p);
		return;
	}
	if (a.index->n_op != REG)
		return;
	if (issymbol(a.base)) {
		name = a.base->n_left->n_name;
		a.disp += getlval(a.base->n_left);
	} else if (a.base->n_op == REG)
		base = a.base->n_rval;
	else if (inframe(a.base))
		via = VIAPACK((int)getlval(a.base));
	else
		return;
	q->n_op = OREG;
	setlval(q, a.disp);
	q->n_name = name;
	q->n_rval = R2PACK(base, a.index->n_rval, a.shift) + via;
	tfree(p);
}

/*
 * Shape matches for UMUL.  Cooperates with offstar().
 */
int
shumul(NODE *p, int shape)
{
	if (x2debug)
		printf("shumul(%p)\n", p);

	if (shape & SOREG)
		return SROREG;
	return SRNOPE;
}

/*
 * Rewrite operations on binary operators (like +, -, etc...).
 * Called as a result of table lookup.
 */
int
setbin(NODE *p)
{
	return 0;
}

/* setup for assignment operator */
int
setasg(NODE *p, int cookie)
{
	return 0;
}

/* setup for unary operator */
int
setuni(NODE *p, int cookie)
{
	return 0;
}

/*
 * Set evaluation order of a binary node if it differs from default.
 */
int
setorder(NODE *p)
{
	return 0;
}

/*
 * Set registers in calling conventions live.  Arguments are on the stack.
 */
int *
livecall(NODE *p)
{
	static int r[] = { -1 };

	return r;
}

/*
 * Whether a function may change R4 to R7: see RSTATUS.
 */
int
stranger(NODE *p)
{
#ifdef GCC_COMPAT
	struct attr *ap = p->n_left->n_ap;

	if (attr_find(ap, GCC_ATYP_STDCALL) || attr_find(ap, GCC_ATYP_NOSAVED))
		return 1;
#endif
	return xkeepregs == 0 || (xkeepregs == 2 && p->n_left->n_op != ICON);
}

int *
callkills(NODE *p)
{
	static int none[] = { -1 };
	static int all[] = { R4, R5, R6, R7, R4R5, R6R7, -1 };

	return stranger(p) ? all : none;
}

/*
 * Signal whether the instruction is acceptable for this target.
 */
int
acceptable(struct optab *op)
{
	return 1;
}
