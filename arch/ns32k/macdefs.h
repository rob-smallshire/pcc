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

/*
 * Machine-dependent defines for both passes: National Semiconductor
 * NS32016 with NS32081 FPU, as in the Acorn 32016 Second Processor.
 */

/*
 * Convert (multi-)character constant to integer.
 */
#define makecc(val,i)	lastcon = i ? (val<<8)|lastcon : val

/*
 * CXP pushes MOD and the return address, and ENTER pushes FP, so the
 * first argument is at 12(FP).
 */
#define ARGINIT		96	/* # bits above fp where arguments start */
#define AUTOINIT	0	/* # bits below fp where automatics start */

/*
 * Storage space requirements
 */
#define SZCHAR		8
#define SZBOOL		8
#define SZSHORT		16
#define SZINT		32
#define SZLONG		32
#define SZPOINT(t)	32
#define SZLONGLONG	64
#define SZFLOAT		32
#define SZDOUBLE	64
#define SZLDOUBLE	64

/*
 * Alignment constraints.  The CPU has none; these match Acorn's cc.
 */
#define ALCHAR		8
#define ALBOOL		8
#define ALSHORT		16
#define ALINT		32
#define ALLONG		32
#define ALPOINT		32
#define ALLONGLONG	32
#define ALFLOAT		32
#define ALDOUBLE	32
#define ALLDOUBLE	32
/* #undef ALSTRUCT	struct alignment is member defined */
#define ALSTACK		32
#define ALMAX		32

/*
 * Min/max values.
 */
#define MIN_CHAR	-128
#define MAX_CHAR	127
#define MAX_UCHAR	255
#define MIN_SHORT	-32768
#define MAX_SHORT	32767
#define MAX_USHORT	65535
#define MIN_INT		(-0x7fffffff-1)
#define MAX_INT		0x7fffffff
#define MAX_UNSIGNED	0xffffffffU
#define MIN_LONG	MIN_INT
#define MAX_LONG	MAX_INT
#define MAX_ULONG	MAX_UNSIGNED
#define MIN_LONGLONG	0x8000000000000000LL
#define MAX_LONGLONG	0x7fffffffffffffffLL
#define MAX_ULONGLONG	0xffffffffffffffffULL

/* Default char is unsigned, as in Acorn's cc */
#define CHAR_UNSIGNED
#define BOOL_TYPE	UCHAR	/* what used to store _Bool */

/*
 * Use large-enough types.
 */
typedef long long CONSZ;
typedef unsigned long long U_CONSZ;
typedef long long OFFSZ;

#define CONFMT	"%lld"		/* format for printing constants */
#define LABFMT	".L%d"		/* format for printing labels */
#define STABLBL	".LL%d"		/* format for stab (debugging) labels */

#define STACK_DOWN		/* stack grows negatively for automatics */

#undef	FIELDOPS		/* no bit-field instructions used yet */
#define TARGET_ENDIAN TARGET_LE
#define MYINSTRING		/* the assembler has no .ascii */
#define MYVAARGSZ	SZINT		/* arguments take whole words */
#define MYALIGN			/* alignment is in bytes */
#define MYDOTFILE		/* the assembler has no .file */
#define printdotfile(x)

/* compares can give their value, but for those of 64-bit integers */
#define KEEPLOGOPVALUE_T(t)	(ISPTR(t) || ((t) >= CHAR && (t) <= ULONG) || \
				 ((t) >= FLOAT && (t) <= LDOUBLE))
#define KEEPLOGOPVALUE(p)	(KEEPLOGOPVALUE_T((p)->n_left->n_type) && \
				 KEEPLOGOPVALUE_T((p)->n_right->n_type))
#define FINDMOPS		/* there are instructions that modify memory */

#define CC_DIV_0	/* division by zero is safe in the compiler */

/* Definitions mostly used in pass2 */

#define BYTEOFF(x)	((x)&03)
#define wdal(k)		(BYTEOFF(k)==0)

#define STOARG(p)
#define STOFARG(p)
#define STOSTARG(p)
#define genfcall(a,b)	gencall(a,b)

/* How many integer registers are needed? (used for stack allocation) */
#define szty(t)	((t) == DOUBLE || (t) == LDOUBLE || \
	(t) == LONGLONG || (t) == ULONGLONG ? 2 : 1)

/*
 * All registers are given a sequential number to
 * identify it which must match rnames[] in local2.c.
 *
 * The classes used on ns32k are:
 *	A - 32-bit general registers
 *	B - even/odd pairs of general registers, for 64-bit integers
 *	C - floating point registers.  Only the even ones are used, as
 *	    a double takes an even/odd pair and starts at the even one.
 */
#define R0	0
#define R1	1
#define R2	2
#define R3	3
#define R4	4
#define R5	5
#define R6	6
#define R7	7

#define R0R1	8
#define R2R3	9
#define R4R5	10
#define R6R7	11

#define F0	12
#define F2	13
#define F4	14
#define F6	15

#define FP	16	/* frame pointer */
#define SP	17	/* stack pointer */

#define MAXREGS	18

/*
 * A called function may change every register, as Acorn's C and Panos do.
 * But with -xkeepregs functions keep R4 to R7, and rely on others to do so,
 * except those with the attribute no_callee_saved_registers or stdcall.
 * With -xkeepregslib they don't rely on functions called through a pointer.
 */
#define RSTATUS \
	SAREG|TEMPREG, SAREG|TEMPREG, SAREG|TEMPREG, SAREG|TEMPREG, \
	SAREG|PERMREG, SAREG|PERMREG, SAREG|PERMREG, SAREG|PERMREG, \
	SBREG|TEMPREG, SBREG|TEMPREG, SBREG, SBREG, \
	SCREG|TEMPREG, SCREG|TEMPREG, SCREG|TEMPREG, SCREG|TEMPREG, \
	0, 0,

#define ROVERLAP \
	{ R0R1, -1 },		\
	{ R0R1, -1 },		\
	{ R2R3, -1 },		\
	{ R2R3, -1 },		\
	{ R4R5, -1 },		\
	{ R4R5, -1 },		\
	{ R6R7, -1 },		\
	{ R6R7, -1 },		\
	{ R0, R1, -1 },		\
	{ R2, R3, -1 },		\
	{ R4, R5, -1 },		\
	{ R6, R7, -1 },		\
	{ -1 },			\
	{ -1 },			\
	{ -1 },			\
	{ -1 },			\
	{ -1 },			\
	{ -1 },

/* Return a register class based on the type of the node */
#define PCLASS(p) (p->n_op == REG && p->n_rval >= FP ? SDREG : \
	p->n_type == FLOAT || p->n_type == DOUBLE || \
	p->n_type == LDOUBLE ? SCREG : p->n_type == LONGLONG || \
	p->n_type == ULONGLONG ? SBREG : SAREG)

#define NUMCLASS	4	/* highest number of reg classes used */

int COLORMAP(int c, int *r);
#define GCLASS(x)	((x) < R0R1 ? CLASSA : (x) < F0 ? CLASSB : \
	(x) < FP ? CLASSC : CLASSD)	/* FP and SP */
#define DECRA(x,y)	(((x) >> (y*6)) & 63)	/* decode encoded regs */
#define ENCRD(x)	(x)		/* Encode dest reg in n_reg */
#define ENCRA1(x)	((x) << 6)	/* A1 */
#define ENCRA2(x)	((x) << 12)	/* A2 */
#define ENCRA(x,y)	((x) << (6+y*6))	/* encode regs in int */

#define RETREG(x)	((x) == FLOAT || (x) == DOUBLE || (x) == LDOUBLE ? F0 : \
	(x) == LONGLONG || (x) == ULONGLONG ? R0R1 : R0)

#define FPREG	FP	/* frame pointer */
#define STKREG	SP	/* stack pointer */

/*
 * Special shapes.
 */
#define SQUICK	(MAXSPECIAL+1)	/* -8 <= constant <= 7, for the quick forms */
#define SMQUICK	(MAXSPECIAL+2)	/* negated constant is quick */
#define SFPREG	(MAXSPECIAL+3)	/* the frame or stack pointer itself */
#define SDISP	(MAXSPECIAL+4)	/* constant fit for a displacement */
#define SSPREG	(MAXSPECIAL+5)	/* the stack pointer itself */
#define SBIT	(MAXSPECIAL+6)	/* a constant with one bit set */
#define SMASK	(MAXSPECIAL+7)	/* 255 or 65535 */
#define SCLEAR	(MAXSPECIAL+8)	/* clears bits of the low half only */
#define SLOW	(MAXSPECIAL+9)	/* has bits in the low half only */
#define SNEAR	(MAXSPECIAL+10)	/* displacement of one or two bytes */
#define SFACTOR	(MAXSPECIAL+11)	/* multiply by it without MULD */
#define SPOWER	(MAXSPECIAL+12)	/* a power of two to divide by */
#define SADDRESS	(MAXSPECIAL+13)	/* what ADDR can give: a variable, or a register and a constant */

/*
 * A function's address is not a plain address but a module descriptor,
 * which needs an instruction of its own.  Pass 1 marks the names of
 * functions with this character for pass 2.
 */
#define FTNMARK	'&'
#define NEARMARK	'#'	/* a function that is called with BSR */
#define ISMARK(c)	((c) == FTNMARK || (c) == NEARMARK)

/*
 * A small table for interference edges in pass 2, as the compiler may run on
 * a 32016 with 1 MB, where a program file also holds its zeros.
 */
#define HASHSZ	1024

/*
 * An address with a pointer in the frame, disp(ptr(fp)) or that with an
 * index, is one with two registers and also the offset of the pointer.  FP
 * instead of the index is none.  See myormake().
 */
#define	VIAFRAME(r)	((r) & (1 << 16))
#define	VIAOFFSET(r)	((((r) >> 17) - 4096) * 4)
#define	VIAPACK(off)	((1 << 16) + (((off) / 4 + 4096) << 17))
#define	VIAOK(off)	(((off) & 3) == 0 && (off) >= -16384 && (off) < 16384)

#define TARGET_CALLKILLS	/* callkills() and saveall() */
#define SPILLSHADOW		/* save a register, not move it to another */

/* i++ is i += 1, and then i - 1: that is a displacement if i is a pointer */
#define POSTINC_OFFSET

struct symtab;
void extuse(struct symtab *);

/*
 * Static functions that are only ever called, and have prototypes, are
 * called with BSR, and return with RET, which also removes the arguments:
 * see isnear().  The other way takes twice as long.
 */
#ifdef LANG_CXX
#define	isnear(sp)	0
#else
int isnear(struct symtab *);
int nearflags(struct symtab *);
#define	TARGET_FTNFLAGS(sp)	nearflags(sp)
#define	TARGET_PRESCAN
void target_prescan(void);
#define	TARGET_AUTOINLINE(sp)	autoinline(sp)
struct symtab;
int autoinline(struct symtab *);
#endif
#define	IF_NEAR		0400		/* and above it the words to remove */
#define	NEARWORDS(f)	((f) >> 9)
#define	TARGET_ARGWORDS(t)	((t) == DOUBLE || (t) == LDOUBLE || \
	(t) == LONGLONG || (t) == ULONGLONG ? 2 : 1)
#define	NEARARGINIT	64	/* # bits above fp where its arguments start */

struct node;
void scaledsums(struct node *, int);	/* in pass 2 */

#define TARGET_FLT_EVAL_METHOD	0	/* all as their type */

/* floating point definitions */
#define USE_IEEEFP_32
#define FLT_PREFIX	IEEEFP_32
#define USE_IEEEFP_64
#define DBL_PREFIX	IEEEFP_64
#define LDBL_PREFIX	IEEEFP_64
#define DEFAULT_FPI_DEFS { &fpi_binary32, &fpi_binary64, &fpi_binary64 }
