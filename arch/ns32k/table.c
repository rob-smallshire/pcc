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

/*
 * Notes:
 *  - Instructions are written in lower case, as most upper case letters
 *    are special in the templates.
 *  - Arithmetic does not set the flags that conditional branches use, so
 *    only compares have FORCC.
 *  - Almost all operands may be anything, in register or memory.
 *  - Addresses of symbols never get here as SCON, except in calls.
 *    See fixaddrs().
 */

#define TLL	TLONGLONG|TULONGLONG
#define TBYTE	TCHAR|TUCHAR
#define THALF	TSHORT|TUSHORT
#define TWORD	TINT|TUNSIGNED|TPOINT
#define TAREG	TBYTE|THALF|TWORD
#define TFP	TFLOAT|TDOUBLE|TLDOUBLE
#define TDBL	TDOUBLE|TLDOUBLE

#define SMEM	SNAME|SOREG

#define XSL(c)	NEEDS(NREG(c, 1), NSL(c))
#define NAREG	NEEDS(NREG(A, 1))
#define NBREG	NEEDS(NREG(B, 1))
#define NCREG	NEEDS(NREG(C, 1))

struct optab table[] = {
/* First entry must be an empty entry */
{ -1, FOREFF, SANY, TANY, SANY, TANY, 0, 0, "", },

/*
 * Conversions.
 */
{ PCONV,	INAREG,
	SAREG,	TWORD,
	SAREG,	TWORD,
		0,	RLEFT,
		"", },

{ PCONV,	INAREG,
	SAREG|SMEM,	TBYTE|THALF,
	SAREG,	TWORD,
		XSL(A),	RESC1,
		"	ZC AL,A1\n", },

{ PCONV,	INAREG,
	SBREG|SMEM,	TLL,
	SAREG,	TWORD,
		NAREG,	RESC1,
		"	movd AL,A1\n", },

/* to the same length, or shorter: nothing to do in a register */
{ SCONV,	INAREG,
	SAREG,	TWORD,
	SAREG,	TAREG,
		0,	RLEFT,
		"", },

{ SCONV,	INAREG,
	SAREG,	THALF,
	SAREG,	TBYTE|THALF,
		0,	RLEFT,
		"", },

{ SCONV,	INAREG,
	SAREG,	TBYTE,
	SAREG,	TBYTE,
		0,	RLEFT,
		"", },

/* to longer */
{ SCONV,	INAREG,
	SAREG|SMEM,	THALF,
	SAREG,	TWORD,
		XSL(A),	RESC1,
		"	ZC AL,A1\n", },

{ SCONV,	INAREG,
	SAREG|SMEM,	TBYTE,
	SAREG,	THALF|TWORD,
		XSL(A),	RESC1,
		"	ZC AL,A1\n", },

/* to and from 64 bits */
{ SCONV,	INAREG,
	SBREG|SMEM,	TLL,
	SAREG,	TAREG,
		NAREG,	RESC1,
		"	movd AL,A1\n", },

{ SCONV,	INBREG,
	SBREG,	TLL,
	SBREG,	TLL,
		0,	RLEFT,
		"", },

{ SCONV,	INBREG,
	SAREG|SMEM,	TINT,
	SBREG,	TLL,
		NBREG,	RESC1,
		"	movd AL,A1\n	movd A1,U1\n	ashd -31,U1\n", },

{ SCONV,	INBREG,
	SAREG|SMEM,	TUNSIGNED|TPOINT,
	SBREG,	TLL,
		NBREG,	RESC1,
		"	movd AL,A1\n	movqd 0,U1\n", },

{ SCONV,	INBREG,
	SAREG|SMEM,	TCHAR|TSHORT,
	SBREG,	TLL,
		NBREG,	RESC1,
		"	ZC AL,A1\n	movd A1,U1\n	ashd -31,U1\n", },

{ SCONV,	INBREG,
	SAREG|SMEM,	TUCHAR|TUSHORT,
	SBREG,	TLL,
		NBREG,	RESC1,
		"	ZC AL,A1\n	movqd 0,U1\n", },

/* integer to floating point */
{ SCONV,	INCREG,
	SAREG|SMEM,	TCHAR|TSHORT|TINT,
	SCREG,	TFP,
		NCREG,	RESC1,
		"	movZLZA AL,A1\n", },

{ SCONV,	INCREG,
	SAREG|SMEM,	TUCHAR|TUSHORT,
	SCREG,	TFP,
		NEEDS(NREG(A, 1), NREG(C, 1)),	RESC2,
		"	ZC AL,A1\n	movdZA A1,A2\n", },

{ SCONV,	INCREG,
	SAREG|SMEM,	TUNSIGNED,
	SCREG,	TFP,
		NCREG,	RESC1,
		"ZU", },

/* floating point to integer */
{ SCONV,	INAREG,
	SCREG|SMEM,	TFP,
	SAREG,	TINT|TBYTE|THALF,
		NAREG,	RESC1,
		"	truncZLd AL,A1\n", },

{ SCONV,	INAREG,
	SCREG|SMEM,	TFP,
	SAREG,	TUNSIGNED,
		NEEDS(NREG(A, 1), NREG(C, 1)),	RESC1,
		"ZV", },

/* between floating point types */
{ SCONV,	INCREG,
	SCREG,	TFLOAT,
	SCREG,	TFLOAT,
		0,	RLEFT,
		"", },

{ SCONV,	INCREG,
	SCREG,	TDBL,
	SCREG,	TDBL,
		0,	RLEFT,
		"", },

{ SCONV,	INCREG,
	SCREG|SMEM,	TFLOAT,
	SCREG,	TDBL,
		XSL(C),	RESC1,
		"	movfl AL,A1\n", },

{ SCONV,	INCREG,
	SCREG|SMEM,	TDBL,
	SCREG,	TFLOAT,
		XSL(C),	RESC1,
		"	movlf AL,A1\n", },

/*
 * Subroutine calls.  A function pointer holds a module descriptor, which
 * must be in memory to be called.
 */
#define DOCALL(op, cookie, needs, rtype, res, pre, post)			\
{ op,	cookie,								\
	SCON,	TANY,							\
	SANY,	rtype,							\
		needs,	res,						\
		pre "	ZK\n" post, },				\
{ op,	cookie,								\
	SMEM,	TANY,							\
	SANY,	rtype,							\
		needs,	res,						\
		pre "	cxpd AL\n" post, },

DOCALL(CALL, FOREFF, 0, TANY, 0, "", "ZB")
DOCALL(UCALL, FOREFF, 0, TANY, 0, "", "")
DOCALL(CALL, INAREG, XSL(A), TAREG, RESC1, "", "ZB")
DOCALL(UCALL, INAREG, XSL(A), TAREG, RESC1, "", "")
DOCALL(CALL, INBREG, NBREG, TLL, RESC1, "", "ZB")
DOCALL(UCALL, INBREG, NBREG, TLL, RESC1, "", "")
DOCALL(CALL, INCREG, NCREG, TFP, RESC1, "", "ZB")
DOCALL(UCALL, INCREG, NCREG, TFP, RESC1, "", "")
DOCALL(STCALL, FOREFF, 0, TANY, 0, "ZP", "ZB")
DOCALL(USTCALL, FOREFF, 0, TANY, 0, "ZP", "ZB")
DOCALL(STCALL, INAREG, XSL(A), TANY, RESC1, "ZP", "ZBZF")
DOCALL(USTCALL, INAREG, XSL(A), TANY, RESC1, "ZP", "ZBZF")

/* the pointer is in a register: store it first */
#define REGCALL0(op, pre, post)						\
{ op,	FOREFF,								\
	SAREG,	TANY,							\
	SANY,	TANY,							\
		NEEDS(NTEMP(1)),	0,				\
		pre "	movd AL,A1\n	cxpd A1\n" post, },
#define REGCALL(op, cookie, cl, rtype, pre, post)			\
{ op,	cookie,								\
	SAREG,	TANY,							\
	SANY,	rtype,							\
		NEEDS(NREG(cl, 1), NTEMP(1)),	RESC1,			\
		pre "	movd AL,A2\n	cxpd A2\n" post, },

REGCALL0(CALL, "", "ZB")
REGCALL0(UCALL, "", "")
REGCALL0(STCALL, "ZP", "ZB")
REGCALL0(USTCALL, "ZP", "ZB")
REGCALL(CALL, INAREG, A, TAREG, "", "ZB")
REGCALL(UCALL, INAREG, A, TAREG, "", "")
REGCALL(CALL, INBREG, B, TLL, "", "ZB")
REGCALL(UCALL, INBREG, B, TLL, "", "")
REGCALL(CALL, INCREG, C, TFP, "", "ZB")
REGCALL(UCALL, INCREG, C, TFP, "", "")
REGCALL(STCALL, INAREG, A, TANY, "ZP", "ZBZF")
REGCALL(USTCALL, INAREG, A, TANY, "ZP", "ZBZF")

/*
 * Function arguments
 */
{ FUNARG,	FOREFF,
	SQUICK,	TWORD,
	SANY,	TANY,
		0,	RNULL,
		"	movqd AL,tos\n", },

{ FUNARG,	FOREFF,
	SADDRESS,	TANY,
	SANY,	TANY,
		0,	RNULL,
		"	addr AL,tos\n", },

{ FUNARG,	FOREFF,
	SAREG|SMEM|SCON,	TWORD,
	SANY,	TANY,
		0,	RNULL,
		"	ZHAL,tos\n", },

{ FUNARG,	FOREFF,
	SAREG|SMEM,	TBYTE|THALF,
	SANY,	TANY,
		0,	RNULL,
		"	ZC AL,tos\n", },

{ FUNARG,	FOREFF,
	SBREG|SMEM|SCON,	TLL,
	SANY,	TANY,
		0,	RNULL,
		"	movd UL,tos\n	movd AL,tos\n", },

{ FUNARG,	FOREFF,
	SCREG|SMEM,	TFP,
	SANY,	TANY,
		0,	RNULL,
		"	movZL AL,tos\n", },

/*
 * Structure assignment.
 */
{ STASG,	INAREG|FOREFF,
	SMEM,	TANY,
	SAREG,	TPTRTO|TANY,
		NEEDS(NRIGHT(R1), NOLEFT(R0), NOLEFT(R1), NEVER(R0),
		    NEVER(R1), NEVER(R2)),	RDEST,
		"F	movd r1,tos\nZQF	movd tos,r1\n", },

/*
 * Assignment.
 */
{ ASSIGN,	FOREFF,
	SAREG|SMEM,	TAREG,
	SAREG|SMEM|SCON,	TAREG,
		0,	0,
		"	ZIAR,AL\n", },

{ ASSIGN,	FOREFF,
	SMEM,	TWORD,
	SADDRESS,	TANY,
		0,	0,
		"	addr AR,AL\n", },

{ ASSIGN,	FOREFF|INAREG,
	SAREG,	TAREG,
	SAREG|SMEM|SCON,	TAREG,
		0,	RDEST,
		"	ZIAR,AL\n", },

{ ASSIGN,	FOREFF|INAREG,
	SAREG|SMEM,	TAREG,
	SAREG,	TAREG,
		0,	RDEST,
		"	movZA AR,AL\n", },

{ ASSIGN,	FOREFF|INBREG,
	SBREG,	TLL,
	SMEM|SCON,	TLL,
		0,	RDEST,
		"ZM", },

{ ASSIGN,	FOREFF|INBREG,
	SBREG|SMEM,	TLL,
	SBREG,	TLL,
		0,	RDEST,
		"	movd AR,AL\n	movd UR,UL\n", },

{ ASSIGN,	FOREFF,
	SMEM,	TLL,
	SCON,	TLL,
		0,	0,
		"	movd AR,AL\n	movd UR,UL\n", },

{ ASSIGN,	FOREFF,
	SCREG|SMEM,	TFP,
	SCREG|SMEM,	TFP,
		0,	0,
		"	movZA AR,AL\n", },

{ ASSIGN,	FOREFF|INCREG,
	SCREG,	TFP,
	SCREG|SMEM,	TFP,
		0,	RDEST,
		"	movZA AR,AL\n", },

{ ASSIGN,	FOREFF|INCREG,
	SCREG|SMEM,	TFP,
	SCREG,	TFP,
		0,	RDEST,
		"	movZA AR,AL\n", },

/*
 * Add and subtract small numbers.
 */
{ PLUS,	INAREG|FOREFF,
	SAREG|SMEM,	TAREG,
	SQUICK,	TANY,
		0,	RLEFT,
		"	addqZL AR,AL\n", },

/* allocate on the stack */
{ MINUS,	FOREFF,
	SSPREG,	TWORD,
	SAREG|SMEM|SCON,	TWORD,
		0,	RLEFT,
		"	adjspd AR\n", },

{ ASSIGN,	FOREFF,
	SSPREG,	TWORD,
	SAREG|SMEM,	TWORD,
		0,	0,
		"	lprd sp,AR\n", },

{ MINUS,	INAREG|FOREFF,
	SAREG|SMEM,	TAREG,
	SMQUICK,	TANY,
		0,	RLEFT,
		"	addqZL ZN,AL\n", },

/* three operands; FP is only good as the base of an address */
{ PLUS,	INAREG,
	SFPREG,	TWORD,
	SCON,	TWORD,
		NAREG,	RESC1,
		"	addr AR(AL),A1\n", },

{ MINUS,	INAREG,
	SFPREG,	TWORD,
	SCON,	TWORD,
		NAREG,	RESC1,
		"	addr ZN(AL),A1\n", },

/* as short as it can be, and quicker than ADDD with a constant */
{ PLUS,	FOREFF,
	SAREG,	TWORD,
	SNEAR,	TWORD,
		0,	RLEFT,
		"	addr AR(AL),AL\n", },

{ PLUS,	INAREG,
	SAREG,	TWORD,
	SDISP,	TWORD,
		XSL(A),	RESC1,
		"	addr AR(AL),A1\n", },

/*
 * Bits of the low half: a shorter constant.
 */
{ AND,	INAREG,
	SAREG|SMEM,	TWORD,
	SMASK,	TWORD,
		XSL(A),	RESC1,
		"	movzZOd AL,A1\n", },

{ AND,	INAREG|FOREFF,
	SAREG|SMEM,	TWORD,
	SCLEAR,	TWORD,
		0,	RLEFT,
		"	bicZcAL\n", },

{ OR,	INAREG|FOREFF,
	SAREG|SMEM,	TWORD,
	SLOW,	TWORD,
		0,	RLEFT,
		"	orZO AR,AL\n", },

{ ER,	INAREG|FOREFF,
	SAREG|SMEM,	TWORD,
	SLOW,	TWORD,
		0,	RLEFT,
		"	xorZO AR,AL\n", },

/* a test of one bit: cbgen() then knows that the result is in F */
{ AND,	FORCC,
	SAREG|SMEM,	TAREG,
	SBIT,	TAREG,
		0,	RESCC,
		"	tbitZX\n", },

/*
 * Simple ops (add, sub, and, or, xor)
 */
{ OPSIMP,	INAREG|FOREFF,
	SAREG|SMEM,	TWORD,
	SAREG|SMEM|SCON,	TWORD,
		0,	RLEFT,
		"	Od AR,AL\n", },

{ OPSIMP,	INAREG|FOREFF,
	SAREG|SMEM,	THALF,
	SAREG|SMEM|SCON,	THALF,
		0,	RLEFT,
		"	Ow AR,AL\n", },

{ OPSIMP,	INAREG|FOREFF,
	SAREG|SMEM,	TBYTE,
	SAREG|SMEM|SCON,	TBYTE,
		0,	RLEFT,
		"	Ob AR,AL\n", },

{ PLUS,	INBREG|FOREFF,
	SBREG|SMEM,	TLL,
	SBREG|SMEM|SCON,	TLL,
		0,	RLEFT,
		"	addd AR,AL\n	addcd UR,UL\n", },

{ MINUS,	INBREG|FOREFF,
	SBREG|SMEM,	TLL,
	SBREG|SMEM|SCON,	TLL,
		0,	RLEFT,
		"	subd AR,AL\n	subcd UR,UL\n", },

{ OPSIMP,	INBREG|FOREFF,
	SBREG|SMEM,	TLL,
	SBREG|SMEM|SCON,	TLL,
		0,	RLEFT,
		"	Od AR,AL\n	Od UR,UL\n", },

{ OPFLOAT,	INCREG|FOREFF,
	SCREG|SMEM,	TFLOAT,
	SCREG|SMEM,	TFLOAT,
		0,	RLEFT,
		"	Of AR,AL\n", },

{ OPFLOAT,	INCREG|FOREFF,
	SCREG|SMEM,	TDBL,
	SCREG|SMEM,	TDBL,
		0,	RLEFT,
		"	Ol AR,AL\n", },

/*
 * Shifts.  The count is a signed byte: negative is right.
 */
{ LS,	INAREG|FOREFF,
	SAREG|SMEM,	TAREG,
	SAREG|SMEM|SCON,	TAREG,
		0,	RLEFT,
		"	lshZL AR,AL\n", },

{ RS,	INAREG|FOREFF,
	SAREG|SMEM,	TCHAR|TSHORT|TINT,
	SCON,	TAREG,
		0,	RLEFT,
		"	ashZL ZN,AL\n", },

{ RS,	INAREG|FOREFF,
	SAREG|SMEM,	TUCHAR|TUSHORT|TUNSIGNED,
	SCON,	TAREG,
		0,	RLEFT,
		"	lshZL ZN,AL\n", },

{ RS,	INAREG|FOREFF,
	SAREG|SMEM,	TCHAR|TSHORT|TINT,
	SAREG|SMEM,	TAREG,
		NAREG,	RLEFT,
		"	negb AR,A1\n	ashZL A1,AL\n", },

{ RS,	INAREG|FOREFF,
	SAREG|SMEM,	TUCHAR|TUSHORT|TUNSIGNED,
	SAREG|SMEM,	TAREG,
		NAREG,	RLEFT,
		"	negb AR,A1\n	lshZL A1,AL\n", },

/*
 * Multiply and divide.
 */
/* 32 bits by 32 to 64, unsigned: see fixcalls() */
{ MUL,	INBREG,
	SBREG,	TLL,
	SAREG|SMEM,	TUNSIGNED,
		0,	RLEFT,
		"	meid AR,AL\n", },

/* MULD takes 82 clocks; an ADDR with an index 18, and a shift 15 */
{ MUL,	INAREG,
	SAREG,	TWORD,
	SFACTOR,	TWORD,
		NAREG,	RESC1,
		"ZY", },

{ MUL,	FOREFF,
	SAREG,	TWORD,
	SFACTOR,	TWORD,
		NAREG,	RLEFT,
		"ZY	movd A1,AL\n", },

{ MUL,	INAREG|FOREFF,
	SAREG|SMEM,	TWORD,
	SAREG|SMEM|SCON,	TWORD,
		0,	RLEFT,
		"	muld AR,AL\n", },

{ MUL,	INAREG|FOREFF,
	SAREG|SMEM,	THALF,
	SAREG|SMEM|SCON,	THALF,
		0,	RLEFT,
		"	mulw AR,AL\n", },

{ MUL,	INAREG|FOREFF,
	SAREG|SMEM,	TBYTE,
	SAREG|SMEM|SCON,	TBYTE,
		0,	RLEFT,
		"	mulb AR,AL\n", },

/* by a power of two: QUOD and REMD take 120 clocks */
{ DIV,	INAREG,
	SAREG|SMEM,	TINT,
	SPOWER,	TINT,
		XSL(A),	RESC1,
		"ZmZS	ashd ZE,A1\n", },

{ MOD,	INAREG,
	SAREG,	TINT,
	SPOWER,	TINT,
		NAREG,	RESC1,
		"	movd AL,A1\n	andd ZG,A1\nZq", },

{ DIV,	INAREG|FOREFF,
	SAREG|SMEM,	TCHAR|TSHORT|TINT,
	SAREG|SMEM|SCON,	TCHAR|TSHORT|TINT,
		0,	RLEFT,
		"	quoZL AR,AL\n", },

{ MOD,	INAREG|FOREFF,
	SAREG|SMEM,	TCHAR|TSHORT|TINT,
	SAREG|SMEM|SCON,	TCHAR|TSHORT|TINT,
		0,	RLEFT,
		"	remZL AR,AL\n", },

/* DEI: the remainder is left in the even register, the quotient in the odd */
{ DIV,	INAREG,
	SAREG|SMEM|SCON,	TUNSIGNED|TPOINT,
	SAREG|SMEM|SCON,	TUNSIGNED|TPOINT,
		NEEDS(NREG(A, 1), NREG(B, 1)),	RESC1,
		"	movd AL,A2\n	movqd 0,U2\n	deid AR,A2\n"
		"	movd U2,A1\n", },

{ MOD,	INAREG,
	SAREG|SMEM|SCON,	TUNSIGNED|TPOINT,
	SAREG|SMEM|SCON,	TUNSIGNED|TPOINT,
		NEEDS(NREG(A, 1), NREG(B, 1)),	RESC1,
		"	movd AL,A2\n	movqd 0,U2\n	deid AR,A2\n"
		"	movd A2,A1\n", },

/*
 * Jumps.
 */
{ GOTO,	FOREFF,
	SCON,	TANY,
	SANY,	TANY,
		0,	RNOP,
		"	br LL\n", },

{ GOTO,	FOREFF,
	SAREG,	TANY,
	SANY,	TANY,
		0,	RNOP,
		"	jump 0(AL)\n", },

{ SWITCH,	FOREFF,
	SAREG,	TUNSIGNED,
	SANY,	TANY,
		0,	0,
		"ZW", },

/*
 * Compares.
 */
{ EQ,	FORCC,
	SAREG|SMEM,	TAREG,
	SQUICK,	TANY,
		0,	RESCC,
		"	cmpqZL AR,AL\n", },

{ NE,	FORCC,
	SAREG|SMEM,	TAREG,
	SQUICK,	TANY,
		0,	RESCC,
		"	cmpqZL AR,AL\n", },

{ OPLOG,	FORCC,
	SAREG|SMEM|SCON,	TWORD,
	SAREG|SMEM|SCON,	TWORD,
		0,	RESCC,
		"	cmpd AL,AR\n", },

{ OPLOG,	FORCC,
	SAREG|SMEM|SCON,	THALF,
	SAREG|SMEM|SCON,	THALF,
		0,	RESCC,
		"	cmpw AL,AR\n", },

{ OPLOG,	FORCC,
	SAREG|SMEM|SCON,	TBYTE,
	SAREG|SMEM|SCON,	TBYTE,
		0,	RESCC,
		"	cmpb AL,AR\n", },

{ OPLOG,	FORCC,
	SBREG|SMEM|SCON,	TLL,
	SBREG|SMEM|SCON,	TLL,
		0,	0,
		"ZJ", },

{ OPLOG,	FORCC,
	SCREG|SMEM,	TFP,
	SCREG|SMEM,	TFP,
		0,	RESCC,
		"	cmpZL AL,AR\n", },

/*
 * Compares for their value, 0 or 1 (see KEEPLOGOPVALUE).
 */
{ EQ,	INAREG,
	SAREG|SMEM,	TAREG,
	SQUICK,	TANY,
		NAREG,	RESC1,
		"	cmpqZL AR,AL\n	ZT A1\n", },

{ NE,	INAREG,
	SAREG|SMEM,	TAREG,
	SQUICK,	TANY,
		NAREG,	RESC1,
		"	cmpqZL AR,AL\n	ZT A1\n", },

{ OPLOG,	INAREG,
	SAREG|SMEM|SCON,	TWORD,
	SAREG|SMEM|SCON,	TWORD,
		NAREG,	RESC1,
		"	cmpd AL,AR\n	ZT A1\n", },

{ OPLOG,	INAREG,
	SAREG|SMEM|SCON,	THALF,
	SAREG|SMEM|SCON,	THALF,
		NAREG,	RESC1,
		"	cmpw AL,AR\n	ZT A1\n", },

{ OPLOG,	INAREG,
	SAREG|SMEM|SCON,	TBYTE,
	SAREG|SMEM|SCON,	TBYTE,
		NAREG,	RESC1,
		"	cmpb AL,AR\n	ZT A1\n", },

{ OPLOG,	INAREG,
	SCREG|SMEM,	TFP,
	SCREG|SMEM,	TFP,
		NAREG,	RESC1,
		"	cmpZL AL,AR\n	ZT A1\n", },

/*
 * Convert LTYPE to reg.
 */
{ OPLTYPE,	INAREG,
	SANY,	TANY,
	SAREG|SMEM|SCON,	TAREG,
		NAREG,	RESC1,
		"	ZIAR,A1\n", },

{ OPLTYPE,	INAREG,
	SANY,	TANY,
	SFPREG,	TANY,
		NAREG,	RESC1,
		"	sprd AR,A1\n", },

{ OPLTYPE,	INBREG,
	SANY,	TANY,
	SBREG,	TLL,
		NBREG,	RESC1,
		"	movd AR,A1\n	movd UR,U1\n", },

{ OPLTYPE,	INBREG,
	SANY,	TANY,
	SMEM|SCON,	TLL,
		NBREG,	RESC1,
		"ZM", },

{ OPLTYPE,	INCREG,
	SANY,	TANY,
	SCREG|SMEM,	TFP,
		NCREG,	RESC1,
		"	movZA AR,A1\n", },

/*
 * Indirection.
 */
{ UMUL,	INAREG,
	SANY,	TPOINT,
	SOREG,	TAREG,
		XSL(A),	RESC1,
		"	movZA AL,A1\n", },

{ UMUL,	INBREG,
	SANY,	TPOINT,
	SOREG,	TLL,
		NBREG,	RESC1,
		"ZM", },

{ UMUL,	INCREG,
	SANY,	TPOINT,
	SOREG,	TFP,
		NCREG,	RESC1,
		"	movZA AL,A1\n", },

{ ADDROF,	INAREG,
	SNAME,	TANY,
	SAREG,	TANY,
		NAREG,	RESC1,
		"	ZD,A1\n", },

{ ADDROF,	INAREG,
	SOREG,	TANY,
	SAREG,	TANY,
		XSL(A),	RESC1,
		"	addr AL,A1\n", },

/*
 * Unary operators.
 */
{ UMINUS,	INAREG,
	SAREG|SMEM,	TAREG,
	SANY,	TANY,
		XSL(A),	RESC1,
		"	negZL AL,A1\n", },

{ UMINUS,	INBREG,
	SBREG|SMEM,	TLL,
	SANY,	TANY,
		NBREG,	RESC1,
		"	comd AL,A1\n	comd UL,U1\n"
		"	addqd 1,A1\n	addcd 0,U1\n", },

{ UMINUS,	INCREG,
	SCREG|SMEM,	TFP,
	SANY,	TANY,
		XSL(C),	RESC1,
		"	negZL AL,A1\n", },

{ COMPL,	INAREG,
	SAREG|SMEM,	TAREG,
	SANY,	TANY,
		XSL(A),	RESC1,
		"	comZL AL,A1\n", },

{ COMPL,	INBREG,
	SBREG|SMEM,	TLL,
	SANY,	TANY,
		NBREG,	RESC1,
		"	comd AL,A1\n	comd UL,U1\n", },

	/* Default actions for hard trees ... */

# define DF(x) FORREW,SANY,TANY,SANY,TANY,NEEDS(NREWRITE),x,""

{ UMUL, DF( UMUL ), },

{ ASSIGN, DF(ASSIGN), },

{ STASG, DF(STASG), },

{ OPLEAF, DF(NAME), },

{ OPUNARY, DF(UMINUS), },

{ OPANY, DF(BITYPE), },

{ FREE,	FREE,	FREE,	FREE,	FREE,	FREE,	0,	FREE,	"help; I'm in trouble\n" }
};

int tablesize = sizeof(table)/sizeof(table[0]);
