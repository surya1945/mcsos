#include <stdint.h>
#include <mcsos/arch/cpu.h>
#include <mcsos/arch/idt.h>
#include <mcsos/arch/pic.h>
#include <mcsos/arch/pit.h>
#include <mcsos/kernel/log.h>
#include <mcsos/kernel/panic.h>
#include <mcsos/kernel/version.h>

extern char __kernel_start[];
extern char __kernel_end[];

void kmain(void) {
    cpu_cli();
    log_init();
    log_write(MCSOS_NAME);
    log_write(" ");
    log_write(MCSOS_VERSION);
    log_write(" ");
    log_write(MCSOS_MILESTONE);
    log_writeln(" kernel entered");
    log_writeln("[MCSOS:M5] boot: external interrupt bring-up start");

    x86_64_idt_init();

    pic_remap(PIC_MASTER_OFFSET, PIC_SLAVE_OFFSET);
    pic_mask_all();
    pic_unmask_irq(0u);
    log_write("[MCSOS:M5] pic: remapped; mask master=");
    log_key_value_hex64("master", (uint64_t)pic_read_master_mask());
    log_write("[MCSOS:M5] pic: mask slave=");
    log_key_value_hex64("slave",  (uint64_t)pic_read_slave_mask());

    pit_configure_hz(100u);
    log_writeln("[MCSOS:M5] pit: configured 100Hz");

    log_writeln("[MCSOS:M5] sti: enabling interrupts");
    cpu_sti();

    for (;;) {
        cpu_hlt();
    }
}
