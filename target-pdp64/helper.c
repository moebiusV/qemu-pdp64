/*
 * pdp64 exceptions, interrupt lines and state dump.
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include "qemu/osdep.h"
#include "qemu/qemu-print.h"
#include "qemu/main-loop.h"
#include "system/runstate.h"
#include "cpu.h"

void pdp64_cpu_dump_state(CPUState *cs, FILE *f, int flags)
{
    CPUPDP64State *env = cpu_env(cs);
    int i;

    for (i = 0; i < 16; i++) {
        qemu_fprintf(f, "r%-2d %016" PRIx64 "%s", i, env->c.r[i],
                     i % 4 == 3 ? "\n" : "  ");
    }
    qemu_fprintf(f, "pc  %016" PRIx64 "  fpsr %02" PRIx64
                 "  psw %04x\n",
                 env->c.pc,
                 env->c.fpsr, pdp64_psw(&env->c));
}

/* Stop the machine; the qemu process exits with status code. */
void pdp64_stop(CPUPDP64State *env, int code)
{
    CPUState *cs = env_cpu(env);
    bool locked = bql_locked();

    if (!locked) {
        bql_lock();
    }
    qemu_system_shutdown_request_with_code(SHUTDOWN_CAUSE_GUEST_SHUTDOWN, code);
    cpu_interrupt(cs, CPU_INTERRUPT_HALT);
    if (!locked) {
        bql_unlock();
    }
}

void pdp64_report_fault(CPUPDP64State *env, const char *what, uint64_t addr)
{
    fflush(stdout);
    fprintf(stderr, "qemu-system-pdp64: %s at pc=%#" PRIx64 " addr=%#" PRIx64
            "\n", what, env->c.cur_pc, addr);
    pdp64_cpu_dump_state(env_cpu(env), stderr, 0);
    pdp64_stop(env, 139);
}

void pdp64_cpu_do_interrupt(CPUState *cs)
{
    CPUPDP64State *env = cpu_env(cs);

    if (cs->exception_index == EXCP_PDP64_FAULT) {
        env->c.cur_pc = env->c.pc;
        pdp64_report_fault(env, env->fault_what, env->fault_addr);
    } else if (cs->exception_index == EXCP_PDP64_ABORT) {
        cs->exception_index = -1;
        pdp64_enter_abort(env);
    }
    cs->exception_index = -1;
}

/* The priority level of an interrupt is its vector number divided by 32. */
int pdp64_irq_level(int vector)
{
    return vector / 32;
}

/* The asserted line with the highest level; at equal levels the lowest vector. */
bool pdp64_irq_best(const CPUPDP64State *env, int *level, int *vector)
{
    int l;

    for (l = 7; l >= 1; l--) {
        uint32_t group = env->irq_lines[l / 2] >> (32 * (l % 2));

        if (group) {
            *level = l;
            *vector = 32 * l + ctz32(group);
            return true;
        }
    }
    return false;
}
