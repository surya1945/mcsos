#include <stdint.h>
#include <mcsos/arch/idt.h>
#include <mcsos/arch/pic.h>
#include <mcsos/arch/pit.h>
#include <mcsos/kernel/log.h>
#include <mcsos/kernel/panic.h>
#include <mcsos/kernel/vmm.h>
#include <mcsos/kernel/syscall.h>

static const char *exception_names[32] = {
    "#DE Divide Error",
    "#DB Debug",
    "NMI Interrupt",
    "#BP Breakpoint",
    "#OF Overflow",
    "#BR Bound Range Exceeded",
    "#UD Invalid Opcode",
    "#NM Device Not Available",
    "#DF Double Fault",
    "Coprocessor Segment Overrun",
    "#TS Invalid TSS",
    "#NP Segment Not Present",
    "#SS Stack Segment Fault",
    "#GP General Protection Fault",
    "#PF Page Fault",
    "Reserved",
    "#MF x87 Floating-Point Exception",
    "#AC Alignment Check",
    "#MC Machine Check",
    "#XM SIMD Floating-Point Exception",
    "#VE Virtualization Exception",
    "#CP Control Protection Exception",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved",
    "#HV Hypervisor Injection Exception",
    "#VC VMM Communication Exception",
    "#SX Security Exception",
    "Reserved"
};

static uint64_t trap_count;

uint64_t m4_trap_count_for_test(void) { return trap_count; }

void x86_64_trap_dispatch(x86_64_trap_frame_t *frame) {
    KERNEL_ASSERT(frame != (x86_64_trap_frame_t *)0);
    ++trap_count;

    /* IRQ dari PIC: vector 32-47 */
    if (frame->vector >= PIC_MASTER_OFFSET &&
        frame->vector < (uint64_t)(PIC_SLAVE_OFFSET + 8u)) {
        uint8_t irq = (uint8_t)(frame->vector - PIC_MASTER_OFFSET);
        if (irq == 0u) {
            timer_on_irq0();
        } else {
            log_write("[M5] unexpected IRQ=");
            log_key_value_hex64("irq", irq);
        }
        pic_send_eoi(irq);
        return;
    }

    /* Breakpoint: non-fatal */
    if (frame->vector == 3u) {
        log_writeln("[M5] breakpoint handled; returning");
        return;
    }

    /* M10: syscall entry vector 0x80 (kernel-only smoke test) */
    if (frame->vector == MCSOS_SYSCALL_INT80_VECTOR) {
        int64_t ret = mcsos_syscall_dispatch(frame->rax, frame->rdi, frame->rsi,
                                              frame->rdx, frame->r10, frame->r8,
                                              frame->r9);
        frame->rax = (uint64_t)ret;
        return;
    }


    /* Page fault: vector 14, dump CR2 sebelum panic */
    if (frame->vector == 14u) {
        uint64_t cr2 = vmm_read_cr2();
        log_writeln("[MCSOS:M7] #PF page fault");
        log_key_value_hex64("cr2", cr2);
        log_key_value_hex64("error_code", frame->error_code);
        log_key_value_hex64("rip", frame->rip);
        log_writeln((frame->error_code & 1u) ? "  protection-violation" : "  non-present");
        log_writeln((frame->error_code & 2u) ? "  write" : "  read");
        log_writeln((frame->error_code & 4u) ? "  user" : "  supervisor");
        if (frame->error_code & 8u)  { log_writeln("  reserved-bit-set"); }
        if (frame->error_code & 16u) { log_writeln("  instruction-fetch"); }
    }

    /* Exception fatal */
    log_write("[M5] exception: ");
    if (frame->vector < 32u)
        log_writeln(exception_names[frame->vector]);
    else
        log_writeln("unknown");
    log_key_value_hex64("vector",     frame->vector);
    log_key_value_hex64("error_code", frame->error_code);
    log_key_value_hex64("rip",        frame->rip);
    KERNEL_PANIC("unrecoverable CPU exception", frame->vector);
}
