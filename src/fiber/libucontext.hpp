// Using https://github.com/kaniini/libucontext
/*
 * Copyright (c) 2020 Ariadne Conill <ariadne@dereferenced.org>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * This software is provided 'as is' and without any warranty, express or
 * implied.  In no event shall the authors be liable for any damages arising
 * from the use of this software.
 */

#pragma once

#include <ilias/defines.hpp>
#include <cstring>
#include <cstdarg>
#include <cstdint>

#if __has_include(<ucontext.h>)
    #include <ucontext.h>
#endif // __has_include(<ucontext.h>)

#if !defined(__GLIBC__ )
    #define ILIAS_NO_UCONTEXT_OP
#endif // __GLIBC__

ILIAS_NS_BEGIN

// Pollyfill of the ucontext on some platform (like android or musl)
namespace sys {
namespace { // NOLINT, enforce internal linkage

#if __has_include(<ucontext.h>)
// On android or musl, the system header provide it
using ::ucontext_t;
#endif // __has_include(<ucontext.h>)

#if __has_include(<ucontext.h>) && !defined(ILIAS_NO_UCONTEXT_OP)
using ::makecontext;
using ::swapcontext;
using ::getcontext;
using ::setcontext;
#elif defined(__x86_64__) || defined(__amd64__)

// MARK: x86_64
// https://github.com/kaniini/libucontext/tree/master/arch/x86_64

// NOLINTBEGIN
// Register indices in mcontext_t::gregs (Linux x86_64 ABI, avoid _GNU_SOURCE requirement on musl)
inline constexpr size_t IDX_R8  = 0;
inline constexpr size_t IDX_R9  = 1;
inline constexpr size_t IDX_R10 = 2;
inline constexpr size_t IDX_R11 = 3;
inline constexpr size_t IDX_R12 = 4;
inline constexpr size_t IDX_R13 = 5;
inline constexpr size_t IDX_R14 = 6;
inline constexpr size_t IDX_R15 = 7;
inline constexpr size_t IDX_RDI = 8;
inline constexpr size_t IDX_RSI = 9;
inline constexpr size_t IDX_RBP = 10;
inline constexpr size_t IDX_RBX = 11;
inline constexpr size_t IDX_RDX = 12;
inline constexpr size_t IDX_RAX = 13;
inline constexpr size_t IDX_RCX = 14;
inline constexpr size_t IDX_RSP = 15;
inline constexpr size_t IDX_RIP = 16;

#ifdef REG_R8
static_assert(IDX_R8  == REG_R8);
static_assert(IDX_R9  == REG_R9);
static_assert(IDX_R10 == REG_R10);
static_assert(IDX_R11 == REG_R11);
static_assert(IDX_R12 == REG_R12);
static_assert(IDX_R13 == REG_R13);
static_assert(IDX_R14 == REG_R14);
static_assert(IDX_R15 == REG_R15);
static_assert(IDX_RDI == REG_RDI);
static_assert(IDX_RSI == REG_RSI);
static_assert(IDX_RBP == REG_RBP);
static_assert(IDX_RBX == REG_RBX);
static_assert(IDX_RDX == REG_RDX);
static_assert(IDX_RAX == REG_RAX);
static_assert(IDX_RCX == REG_RCX);
static_assert(IDX_RSP == REG_RSP);
static_assert(IDX_RIP == REG_RIP);
#endif // REG_R8

template <typename T>
struct _fpstate_type;
template <typename T>
struct _fpstate_type<T *> {
    using type = T;
};

template <size_t N>
inline constexpr size_t REG_OFFSET = offsetof(ucontext_t, uc_mcontext.gregs[N]);

inline constexpr size_t FPREGS_OFFSET = offsetof(ucontext_t, uc_mcontext.fpregs);

inline constexpr size_t FPREGSMEM_OFFSET = offsetof(ucontext_t, __fpregs_mem);

inline constexpr size_t MXCSR_OFFSET = offsetof(typename _fpstate_type<::fpregset_t>::type, mxcsr);

// Assertion for ABI
static_assert(REG_OFFSET<IDX_R8> == 40);
static_assert(REG_OFFSET<IDX_RIP> == 168);
static_assert(FPREGS_OFFSET == 224);
static_assert(MXCSR_OFFSET == 24);
static_assert(sizeof(ucontext_t::__fpregs_mem) >= sizeof(typename _fpstate_type<::fpregset_t>::type));

[[using gnu: naked, visibility("hidden")]]
inline auto setcontext(const ucontext_t * /* ucp */) noexcept -> int {
    asm(
        // %rdi = ucp

        // restore x87 FPU env and MXCSR if fpregs != nullptr
        "movq %c[fpregs](%%rdi), %%rcx\n\t"
        "testq %%rcx, %%rcx\n\t"
        "jz 1f\n\t"
        "fldenv (%%rcx)\n\t"
        "ldmxcsr %c[mxcsr](%%rcx)\n"
        "1:\n\t"

        // restore stack pointer and callee-saved registers
        "movq %c[rsp](%%rdi), %%rsp\n\t"
        "movq %c[rbx](%%rdi), %%rbx\n\t"
        "movq %c[rbp](%%rdi), %%rbp\n\t"
        "movq %c[r12](%%rdi), %%r12\n\t"
        "movq %c[r13](%%rdi), %%r13\n\t"
        "movq %c[r14](%%rdi), %%r14\n\t"
        "movq %c[r15](%%rdi), %%r15\n\t"

        // push target RIP onto the new stack for ret
        "movq %c[rip](%%rdi), %%rcx\n\t"
        "pushq %%rcx\n\t"

        // restore return value & argument registers (restore %rdi last)
        "movq %c[rax](%%rdi), %%rax\n\t"
        "movq %c[rsi](%%rdi), %%rsi\n\t"
        "movq %c[rdx](%%rdi), %%rdx\n\t"
        "movq %c[rcx](%%rdi), %%rcx\n\t"
        "movq %c[r8](%%rdi),  %%r8\n\t"
        "movq %c[r9](%%rdi),  %%r9\n\t"
        "movq %c[rdi](%%rdi), %%rdi\n\t"

        "ret\n\t"
        :
        : [r8] "i"(REG_OFFSET<IDX_R8>),
          [r9] "i"(REG_OFFSET<IDX_R9>),
          [r12] "i"(REG_OFFSET<IDX_R12>),
          [r13] "i"(REG_OFFSET<IDX_R13>),
          [r14] "i"(REG_OFFSET<IDX_R14>),
          [r15] "i"(REG_OFFSET<IDX_R15>),
          [rdi] "i"(REG_OFFSET<IDX_RDI>),
          [rsi] "i"(REG_OFFSET<IDX_RSI>),
          [rbp] "i"(REG_OFFSET<IDX_RBP>),
          [rbx] "i"(REG_OFFSET<IDX_RBX>),
          [rdx] "i"(REG_OFFSET<IDX_RDX>),
          [rax] "i"(REG_OFFSET<IDX_RAX>),
          [rcx] "i"(REG_OFFSET<IDX_RCX>),
          [rsp] "i"(REG_OFFSET<IDX_RSP>),
          [rip] "i"(REG_OFFSET<IDX_RIP>),
          [fpregs] "i"(FPREGS_OFFSET),
          [mxcsr] "i"(MXCSR_OFFSET)
        : "memory"
    );
}

[[using gnu: visibility("hidden"), noreturn]]
inline auto _trampoline_tail(ucontext_t *link) noexcept -> void {
    if (!link) {
        ::exit(0);
    }
    sys::setcontext(link);
    __builtin_unreachable();
}

[[using gnu: naked, visibility("hidden")]]
inline auto trampoline() noexcept -> void {
    asm(
        // %rbx points to the stack slot holding uc_link;
        // 8(%rbx) holds &_trampoline_tail arranged by makecontext.
        "movq %rbx, %rsp\n\t"
        "movq (%rsp), %rdi\n\t"
        "movq 8(%rsp), %rax\n\t"
        "andq $-16, %rsp\n\t"
        "call *%rax\n\t"
    );
}

[[using gnu: naked, visibility("hidden")]]
inline auto getcontext(ucontext_t * /* ucp */) noexcept -> int {
    asm(
        // %rdi = ucp

        // save callee-saved registers
        "movq %%rbx, %c[rbx](%%rdi)\n\t"
        "movq %%rbp, %c[rbp](%%rdi)\n\t"
        "movq %%r12, %c[r12](%%rdi)\n\t"
        "movq %%r13, %c[r13](%%rdi)\n\t"
        "movq %%r14, %c[r14](%%rdi)\n\t"
        "movq %%r15, %c[r15](%%rdi)\n\t"

        // save argument registers and return value 0
        "movq %%rdi, %c[rdi](%%rdi)\n\t"
        "movq %%rsi, %c[rsi](%%rdi)\n\t"
        "movq %%rdx, %c[rdx](%%rdi)\n\t"
        "movq %%rcx, %c[rcx](%%rdi)\n\t"
        "movq %%r8,  %c[r8](%%rdi)\n\t"
        "movq %%r9,  %c[r9](%%rdi)\n\t"
        "movq $0,    %c[rax](%%rdi)\n\t"

        // save return address (RIP) and caller's RSP
        "movq (%%rsp), %%rcx\n\t"
        "movq %%rcx, %c[rip](%%rdi)\n\t"
        "leaq 8(%%rsp), %%rcx\n\t"
        "movq %%rcx, %c[rsp](%%rdi)\n\t"

        // save x87 FPU env (fnstenv masks exceptions, so reload via fldenv) and MXCSR
        "leaq %c[fpregsmem](%%rdi), %%rcx\n\t"
        "movq %%rcx, %c[fpregs](%%rdi)\n\t"
        "fnstenv (%%rcx)\n\t"
        "fldenv (%%rcx)\n\t"
        "stmxcsr %c[mxcsr](%%rcx)\n\t"

        "xorl %%eax, %%eax\n\t"
        "ret\n\t"
        :
        : [r8] "i"(REG_OFFSET<IDX_R8>),
          [r9] "i"(REG_OFFSET<IDX_R9>),
          [r12] "i"(REG_OFFSET<IDX_R12>),
          [r13] "i"(REG_OFFSET<IDX_R13>),
          [r14] "i"(REG_OFFSET<IDX_R14>),
          [r15] "i"(REG_OFFSET<IDX_R15>),
          [rdi] "i"(REG_OFFSET<IDX_RDI>),
          [rsi] "i"(REG_OFFSET<IDX_RSI>),
          [rbp] "i"(REG_OFFSET<IDX_RBP>),
          [rbx] "i"(REG_OFFSET<IDX_RBX>),
          [rdx] "i"(REG_OFFSET<IDX_RDX>),
          [rax] "i"(REG_OFFSET<IDX_RAX>),
          [rcx] "i"(REG_OFFSET<IDX_RCX>),
          [rsp] "i"(REG_OFFSET<IDX_RSP>),
          [rip] "i"(REG_OFFSET<IDX_RIP>),
          [fpregs] "i"(FPREGS_OFFSET),
          [fpregsmem] "i"(FPREGSMEM_OFFSET),
          [mxcsr] "i"(MXCSR_OFFSET)
        : "memory"
    );
}

[[using gnu: visibility("hidden")]]
inline auto makecontext(ucontext_t *ucp, void (*func)(), int argc, ...) noexcept -> void {
    ILIAS_ASSERT(argc >= 0);

    size_t nstack_args = (argc > 6) ? static_cast<size_t>(argc - 6) : 0;
    size_t idx_uc_link = nstack_args + 1;

    auto *sp = reinterpret_cast<uintptr_t *>(
        reinterpret_cast<uintptr_t>(ucp->uc_stack.ss_sp) + ucp->uc_stack.ss_size
    );
    sp -= nstack_args + 2;
    sp = reinterpret_cast<uintptr_t *>((reinterpret_cast<uintptr_t>(sp) & ~uintptr_t{15}) - 8);

    using greg_val_t = decltype(ucp->uc_mcontext.gregs[0] + 0);

    ucp->uc_mcontext.gregs[IDX_RIP] = static_cast<greg_val_t>(reinterpret_cast<uintptr_t>(func));
    ucp->uc_mcontext.gregs[IDX_RBX] = static_cast<greg_val_t>(reinterpret_cast<uintptr_t>(&sp[idx_uc_link]));
    ucp->uc_mcontext.gregs[IDX_RSP] = static_cast<greg_val_t>(reinterpret_cast<uintptr_t>(sp));

    sp[0] = reinterpret_cast<uintptr_t>(&trampoline);
    sp[idx_uc_link] = reinterpret_cast<uintptr_t>(ucp->uc_link);
    sp[idx_uc_link + 1] = reinterpret_cast<uintptr_t>(&_trampoline_tail);

    va_list ap;
    va_start(ap, argc);
    for (int i = 0; i < argc; ++i) {
        auto arg = va_arg(ap, uintptr_t);
        switch (i) {
            case 0: ucp->uc_mcontext.gregs[IDX_RDI] = static_cast<greg_val_t>(arg); break;
            case 1: ucp->uc_mcontext.gregs[IDX_RSI] = static_cast<greg_val_t>(arg); break;
            case 2: ucp->uc_mcontext.gregs[IDX_RDX] = static_cast<greg_val_t>(arg); break;
            case 3: ucp->uc_mcontext.gregs[IDX_RCX] = static_cast<greg_val_t>(arg); break;
            case 4: ucp->uc_mcontext.gregs[IDX_R8]  = static_cast<greg_val_t>(arg); break;
            case 5: ucp->uc_mcontext.gregs[IDX_R9]  = static_cast<greg_val_t>(arg); break;
            default: sp[i - 5] = arg; break;
        }
    }
    va_end(ap);
}

[[using gnu: naked, visibility("hidden")]]
inline auto swapcontext(ucontext_t * /* oucp */, const ucontext_t * /* ucp */) noexcept -> int {
    asm(
        // %rdi = oucp, %rsi = ucp

        // save callee-saved registers into oucp
        "movq %%rbx, %c[rbx](%%rdi)\n\t"
        "movq %%rbp, %c[rbp](%%rdi)\n\t"
        "movq %%r12, %c[r12](%%rdi)\n\t"
        "movq %%r13, %c[r13](%%rdi)\n\t"
        "movq %%r14, %c[r14](%%rdi)\n\t"
        "movq %%r15, %c[r15](%%rdi)\n\t"

        // save argument registers and return value 0 into oucp
        "movq %%rdi, %c[rdi](%%rdi)\n\t"
        "movq %%rsi, %c[rsi](%%rdi)\n\t"
        "movq %%rdx, %c[rdx](%%rdi)\n\t"
        "movq %%rcx, %c[rcx](%%rdi)\n\t"
        "movq %%r8,  %c[r8](%%rdi)\n\t"
        "movq %%r9,  %c[r9](%%rdi)\n\t"
        "movq $0,    %c[rax](%%rdi)\n\t"

        // save return address (RIP) and caller's RSP into oucp
        "movq (%%rsp), %%rcx\n\t"
        "movq %%rcx, %c[rip](%%rdi)\n\t"
        "leaq 8(%%rsp), %%rcx\n\t"
        "movq %%rcx, %c[rsp](%%rdi)\n\t"

        // save x87 FPU env and MXCSR into oucp
        "leaq %c[fpregsmem](%%rdi), %%rcx\n\t"
        "movq %%rcx, %c[fpregs](%%rdi)\n\t"
        "fnstenv (%%rcx)\n\t"
        "fldenv (%%rcx)\n\t"
        "stmxcsr %c[mxcsr](%%rcx)\n\t"

        // restore x87 FPU env and MXCSR from ucp if fpregs != nullptr
        "movq %c[fpregs](%%rsi), %%rcx\n\t"
        "testq %%rcx, %%rcx\n\t"
        "jz 1f\n\t"
        "fldenv (%%rcx)\n\t"
        "ldmxcsr %c[mxcsr](%%rcx)\n"
        "1:\n\t"

        // restore stack pointer and callee-saved registers from ucp
        "movq %c[rsp](%%rsi), %%rsp\n\t"
        "movq %c[rbx](%%rsi), %%rbx\n\t"
        "movq %c[rbp](%%rsi), %%rbp\n\t"
        "movq %c[r12](%%rsi), %%r12\n\t"
        "movq %c[r13](%%rsi), %%r13\n\t"
        "movq %c[r14](%%rsi), %%r14\n\t"
        "movq %c[r15](%%rsi), %%r15\n\t"

        // push target RIP onto the new stack for ret
        "movq %c[rip](%%rsi), %%rcx\n\t"
        "pushq %%rcx\n\t"

        // restore return value & argument registers (restore %rsi last)
        "movq %c[rax](%%rsi), %%rax\n\t"
        "movq %c[rdi](%%rsi), %%rdi\n\t"
        "movq %c[rdx](%%rsi), %%rdx\n\t"
        "movq %c[rcx](%%rsi), %%rcx\n\t"
        "movq %c[r8](%%rsi),  %%r8\n\t"
        "movq %c[r9](%%rsi),  %%r9\n\t"
        "movq %c[rsi](%%rsi), %%rsi\n\t"

        "ret\n\t"
        :
        : [r8] "i"(REG_OFFSET<IDX_R8>),
          [r9] "i"(REG_OFFSET<IDX_R9>),
          [r12] "i"(REG_OFFSET<IDX_R12>),
          [r13] "i"(REG_OFFSET<IDX_R13>),
          [r14] "i"(REG_OFFSET<IDX_R14>),
          [r15] "i"(REG_OFFSET<IDX_R15>),
          [rdi] "i"(REG_OFFSET<IDX_RDI>),
          [rsi] "i"(REG_OFFSET<IDX_RSI>),
          [rbp] "i"(REG_OFFSET<IDX_RBP>),
          [rbx] "i"(REG_OFFSET<IDX_RBX>),
          [rdx] "i"(REG_OFFSET<IDX_RDX>),
          [rax] "i"(REG_OFFSET<IDX_RAX>),
          [rcx] "i"(REG_OFFSET<IDX_RCX>),
          [rsp] "i"(REG_OFFSET<IDX_RSP>),
          [rip] "i"(REG_OFFSET<IDX_RIP>),
          [fpregs] "i"(FPREGS_OFFSET),
          [fpregsmem] "i"(FPREGSMEM_OFFSET),
          [mxcsr] "i"(MXCSR_OFFSET)
        : "memory"
    );
}

// NOLINTEND

#elif defined(__aarch64__)

// MARK: aarch64
// https://github.com/kaniini/libucontext/tree/master/arch/aarch64
/*
 * REG_SZ                = 8
 * MCONTEXT_GREGS        = 184
 * REG_OFFSET(n)         = 184 + n * 8
 *
 *   REG_OFFSET(0)  = 184    REG_OFFSET(16) = 312
 *   REG_OFFSET(2)  = 200    REG_OFFSET(18) = 328
 *   REG_OFFSET(4)  = 216    REG_OFFSET(20) = 344
 *   REG_OFFSET(6)  = 232    REG_OFFSET(22) = 360
 *   REG_OFFSET(8)  = 248    REG_OFFSET(24) = 376
 *   REG_OFFSET(10) = 264    REG_OFFSET(26) = 392
 *   REG_OFFSET(12) = 280    REG_OFFSET(28) = 408
 *   REG_OFFSET(14) = 296    REG_OFFSET(30) = 424
 *
 * SP_OFFSET              = 432
 * PC_OFFSET              = 440
 * PSTATE_OFFSET          = 448
 * FPSIMD_CONTEXT_OFFSET  = 464
 */

// NOLINTBEGIN
// Offsets
template <size_t N>
inline constexpr size_t REG_OFFSET = offsetof(ucontext_t, uc_mcontext.regs[N]);

inline constexpr size_t SP_OFFSET = offsetof(ucontext_t, uc_mcontext.sp);

inline constexpr size_t PC_OFFSET = offsetof(ucontext_t, uc_mcontext.pc);

inline constexpr size_t PSTATE_OFFSET = offsetof(ucontext_t, uc_mcontext.pstate);

inline constexpr size_t RESERVED_OFFSET = offsetof(ucontext_t, uc_mcontext.__reserved);

template <size_t N>
inline constexpr size_t FPSIMD_VREG = offsetof(fpsimd_context, vregs[N]);

// Assertion for ABI
static_assert(REG_OFFSET<0> == 184);
static_assert(REG_OFFSET<30> == 424);
static_assert(SP_OFFSET == 432);
static_assert(PC_OFFSET == 440);
static_assert(PSTATE_OFFSET == 448);

extern "C" // For swapcontext call this
[[using gnu: naked, visibility("hidden")]]
inline auto _ilias_asm_setcontext(ucontext_t *uc) noexcept -> int {
    asm(
        // x0 = ucp

        // restore callee-saved / platform-ish GPRs
        "ldp    x18, x19, [x0, #%c[reg18]]\n\t"
        "ldp    x20, x21, [x0, #%c[reg20]]\n\t"
        "ldp    x22, x23, [x0, #%c[reg22]]\n\t"
        "ldp    x24, x25, [x0, #%c[reg24]]\n\t"
        "ldp    x26, x27, [x0, #%c[reg26]]\n\t"
        "ldp    x28, x29, [x0, #%c[reg28]]\n\t"
        "ldr    x30,      [x0, #%c[reg30]]\n\t"

        // restore stack pointer
        "ldr    x2, [x0, #%c[sp]]\n\t"
        "mov    sp, x2\n\t"

        // restore FP/SIMD callee-saved q8-q15
        "add    x2, x0, #%c[reserved]\n\t"
        "ldp    q8,  q9,  [x2, #%c[v8]]\n\t"
        "ldp    q10, q11, [x2, #%c[v10]]\n\t"
        "ldp    q12, q13, [x2, #%c[v12]]\n\t"
        "ldp    q14, q15, [x2, #%c[v14]]\n\t"

        // target PC
        "ldr    x16, [x0, #%c[pc]]\n\t"

        // restore arguments / return value registers
        "ldp    x2, x3, [x0, #%c[reg2]]\n\t"
        "ldp    x4, x5, [x0, #%c[reg4]]\n\t"
        "ldp    x6, x7, [x0, #%c[reg6]]\n\t"
        "ldp    x0, x1, [x0, #%c[reg0]]\n\t"

        "br     x16\n\t"
        :
        : [reg0] "i"(REG_OFFSET<0>),
          [reg2] "i"(REG_OFFSET<2>),
          [reg4] "i"(REG_OFFSET<4>),
          [reg6] "i"(REG_OFFSET<6>),
          [reg18] "i"(REG_OFFSET<18>),
          [reg20] "i"(REG_OFFSET<20>),
          [reg22] "i"(REG_OFFSET<22>),
          [reg24] "i"(REG_OFFSET<24>),
          [reg26] "i"(REG_OFFSET<26>),
          [reg28] "i"(REG_OFFSET<28>),
          [reg30] "i"(REG_OFFSET<30>),
          [sp] "i"(SP_OFFSET),
          [pc] "i"(PC_OFFSET),
          [reserved] "i"(RESERVED_OFFSET),
          [v8] "i"(FPSIMD_VREG<8>),
          [v10] "i"(FPSIMD_VREG<10>),
          [v12] "i"(FPSIMD_VREG<12>),
          [v14] "i"(FPSIMD_VREG<14>)
        : "memory"
    );
}

inline auto setcontext(ucontext_t *uctxt) noexcept -> int {
	return _ilias_asm_setcontext(uctxt);
}

[[using gnu: visibility("hidden")]]
inline auto trampoline() noexcept -> void {
	ucontext_t *link = nullptr;

	// FETCH_LINKPTR(uc_link);
	asm("mov	%0, x19" : "=r" ((link)));

	if (!link) {
		::exit(0);
	}
	setcontext(link);
}

[[using gnu: naked, visibility("hidden")]]
inline auto getcontext(ucontext_t *uc) noexcept -> int {
    asm(
        "str    xzr, [x0, #%c[reg0]]\n\t"

		/* save x2 and x3 for reuse */
        "stp    x2, x3, [x0, #%c[reg2]]\n\t"

		/* save current program counter in link register */
        "str    x30, [x0, #%c[pc]]\n\t"

		/* save current stack pointer */
        "mov    x2, sp\n\t"
        "str    x2, [x0, #%c[sp]]\n\t"

		/* save pstate */
        "str    xzr, [x0, #%c[pstate]]\n\t"

        "add    x2, x0, #%c[reserved]\n\t"
        "stp    q8,  q9,  [x2, #%c[v8]]\n\t"
        "stp    q10, q11, [x2, #%c[v10]]\n\t"
        "stp    q12, q13, [x2, #%c[v12]]\n\t"
        "stp    q14, q15, [x2, #%c[v14]]\n\t"

		/* save GPRs and return value 0 */
        "mov    x2, x0\n\t"
        "mov    x0, #0\n\t"

        "stp    x0, x1,   [x2, #%c[reg0]]\n\t"
        "stp    x4, x5,   [x2, #%c[reg4]]\n\t"
        "stp    x6, x7,   [x2, #%c[reg6]]\n\t"
        "stp    x8, x9,   [x2, #%c[reg8]]\n\t"
        "stp    x10, x11, [x2, #%c[reg10]]\n\t"
        "stp    x12, x13, [x2, #%c[reg12]]\n\t"
        "stp    x14, x15, [x2, #%c[reg14]]\n\t"
        "stp    x16, x17, [x2, #%c[reg16]]\n\t"
        "stp    x18, x19, [x2, #%c[reg18]]\n\t"
        "stp    x20, x21, [x2, #%c[reg20]]\n\t"
        "stp    x22, x23, [x2, #%c[reg22]]\n\t"
        "stp    x24, x25, [x2, #%c[reg24]]\n\t"
        "stp    x26, x27, [x2, #%c[reg26]]\n\t"
        "stp    x28, x29, [x2, #%c[reg28]]\n\t"
        "str    x30,      [x2, #%c[reg30]]\n\t"

        "ret\n\t"
        :
        : [reg0] "i"(REG_OFFSET<0>),
          [reg2] "i"(REG_OFFSET<2>),
          [reg4] "i"(REG_OFFSET<4>),
          [reg6] "i"(REG_OFFSET<6>),
          [reg8] "i"(REG_OFFSET<8>),
          [reg10] "i"(REG_OFFSET<10>),
          [reg12] "i"(REG_OFFSET<12>),
          [reg14] "i"(REG_OFFSET<14>),
          [reg16] "i"(REG_OFFSET<16>),
          [reg18] "i"(REG_OFFSET<18>),
          [reg20] "i"(REG_OFFSET<20>),
          [reg22] "i"(REG_OFFSET<22>),
          [reg24] "i"(REG_OFFSET<24>),
          [reg26] "i"(REG_OFFSET<26>),
          [reg28] "i"(REG_OFFSET<28>),
          [reg30] "i"(REG_OFFSET<30>),
          [sp] "i"(SP_OFFSET),
          [pc] "i"(PC_OFFSET),
          [pstate] "i"(PSTATE_OFFSET),
          [reserved] "i"(RESERVED_OFFSET),
          [v8] "i"(FPSIMD_VREG<8>),
          [v10] "i"(FPSIMD_VREG<10>),
          [v12] "i"(FPSIMD_VREG<12>),
          [v14] "i"(FPSIMD_VREG<14>)
        : "memory"
    );
}

[[using gnu: visibility("hidden")]]
inline auto makecontext(ucontext_t *ucp, void (*func)(), int argc) noexcept -> void {
	ILIAS_ASSERT(argc == 0);
    if (argc != 0) {
        __builtin_unreachable();
    }

	// arch/aarch64/makecontext.c
	unsigned long *sp;
	// unsigned long *regp;
	// int i;

	sp = (unsigned long *) ((uintptr_t) ucp->uc_stack.ss_sp + ucp->uc_stack.ss_size);
	sp -= argc < 8 ? 0 : argc - 8;
	sp = (unsigned long *) (((uintptr_t) sp & -16L));

	ucp->uc_mcontext.sp = (uintptr_t) sp;
	ucp->uc_mcontext.pc = (uintptr_t) func;
	ucp->uc_mcontext.regs[19] = (uintptr_t) ucp->uc_link;
	ucp->uc_mcontext.regs[30] = (uintptr_t) &trampoline;

	// regp = (void *) &(ucp->uc_mcontext.regs[0]);
}

[[using gnu: naked, visibility("hidden")]]
inline auto swapcontext(ucontext_t *oucp, ucontext_t *ucp) noexcept -> int {
	asm(
		// x0 = oucp
		// x1 = ucp

        "str    xzr, [x0, #%c[reg0]]\n\t"         // REG_OFFSET(0)

		/* save GPRs */
		"stp    x2, x3,   [x0, #%c[reg2]]\n\t"    // REG_OFFSET(2)
		"stp    x4, x5,   [x0, #%c[reg4]]\n\t"    // REG_OFFSET(4)
		"stp    x6, x7,   [x0, #%c[reg6]]\n\t"    // REG_OFFSET(6)
		"stp    x8, x9,   [x0, #%c[reg8]]\n\t"    // REG_OFFSET(8)
		"stp    x10, x11, [x0, #%c[reg10]]\n\t"   // REG_OFFSET(10)
		"stp    x12, x13, [x0, #%c[reg12]]\n\t"   // REG_OFFSET(12)
		"stp    x14, x15, [x0, #%c[reg14]]\n\t"   // REG_OFFSET(14)
		"stp    x16, x17, [x0, #%c[reg16]]\n\t"   // REG_OFFSET(16)
		"stp    x18, x19, [x0, #%c[reg18]]\n\t"   // REG_OFFSET(18)
		"stp    x20, x21, [x0, #%c[reg20]]\n\t"   // REG_OFFSET(20)
		"stp    x22, x23, [x0, #%c[reg22]]\n\t"   // REG_OFFSET(22)
		"stp    x24, x25, [x0, #%c[reg24]]\n\t"   // REG_OFFSET(24)
		"stp    x26, x27, [x0, #%c[reg26]]\n\t"   // REG_OFFSET(26)
		"stp    x28, x29, [x0, #%c[reg28]]\n\t"   // REG_OFFSET(28)
		"str    x30,      [x0, #%c[reg30]]\n\t"   // REG_OFFSET(30)

		/* save current program counter in link register */
		"str    x30, [x0, #%c[pc]]\n\t"         // PC_OFFSET

		/* save current stack pointer */
		"mov    x2, sp\n\t"
		"str    x2, [x0, #%c[sp]]\n\t"          // SP_OFFSET

		/* save pstate */
		"str    xzr, [x0, #%c[pstate]]\n\t"         // PSTATE_OFFSET

		"add    x2, x0, #%c[reserved]\n\t"          // FPSIMD_CONTEXT_OFFSET
		"stp    q8, q9,   [x2, #%c[v8]]\n\t"
		"stp    q10, q11, [x2, #%c[v10]]\n\t"
		"stp    q12, q13, [x2, #%c[v12]]\n\t"
		"stp    q14, q15, [x2, #%c[v14]]\n\t"

		/* context to swap to is in x1 so... we move to x0 and call setcontext */
		/* store our link register in x28 */
		"mov    x28, x30\n\t"

		/* move x1 to x0 and call setcontext */
		"mov    x0, x1\n\t"
		"bl     _ilias_asm_setcontext\n\t"

		/* hmm, we came back here try to return */
		"mov    x30, x28\n\t"
		"ret\n"
        :
        : [reg0] "i"(REG_OFFSET<0>),
          [reg2] "i"(REG_OFFSET<2>),
          [reg4] "i"(REG_OFFSET<4>),
          [reg6] "i"(REG_OFFSET<6>),
          [reg8] "i"(REG_OFFSET<8>),
          [reg10] "i"(REG_OFFSET<10>),
          [reg12] "i"(REG_OFFSET<12>),
          [reg14] "i"(REG_OFFSET<14>),
          [reg16] "i"(REG_OFFSET<16>),
          [reg18] "i"(REG_OFFSET<18>),
          [reg20] "i"(REG_OFFSET<20>),
          [reg22] "i"(REG_OFFSET<22>),
          [reg24] "i"(REG_OFFSET<24>),
          [reg26] "i"(REG_OFFSET<26>),
          [reg28] "i"(REG_OFFSET<28>),
          [reg30] "i"(REG_OFFSET<30>),
          [sp] "i"(SP_OFFSET),
          [pc] "i"(PC_OFFSET),
          [pstate] "i"(PSTATE_OFFSET),
          [reserved] "i"(RESERVED_OFFSET),
          [v8] "i"(FPSIMD_VREG<8>),
          [v10] "i"(FPSIMD_VREG<10>),
          [v12] "i"(FPSIMD_VREG<12>),
          [v14] "i"(FPSIMD_VREG<14>)
        : "memory"
	);
}

// NOLINTEND

#else
	#error "ucontext doesn't support on current platform"
#endif // ILIAS_NO_UCONTEXT_OP

} // namespace
} // namespace sys

ILIAS_NS_END
