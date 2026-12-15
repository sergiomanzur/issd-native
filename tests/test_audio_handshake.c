#include <assert.h>
#include "cpu_state.h"
#include "snes/snes.h"
#include "snes/spc.h"
#include "snes/snes_regs.h"

static Snes snes;
static Snes *g_snes = &snes;
static uint64_t guest_cycle;
static void rtl_audio_wait_for_consumer(void) {}
static void RtlApuLock(void) {}
static void RtlApuUnlock(void) {}
void rtl_sync_apu_to_cpu_locked(void) {
  assert(apu_runToGuestCycle(g_snes->apu, guest_cycle, 1u << 20));
}

/* PRODUCTION HANDSHAKE */

int main(int argc, char **argv) {
  assert(argc == 2);
  Apu *apu = snes.apu = apu_init();
  apu_reset(apu);
  apu->spc->pc = 0x200;
  apu->spc->p = false;
  CpuState cpu = {0};

  if (!strcmp(argv[1], "startup-delay")) {
    /* Original driver starts with 75 timer-0 ticks of readiness delay:
     * target 32 at the SPC's 128-cycle timer prescaler = 307200 cycles.
     * A bounded CPU wait must receive a real echo after that delay. */
    const uint8_t program[] = {
      0x8F,0x20,0xFA, 0x8F,0x01,0xF1, 0x8F,0x4B,0x19,
      0xE4,0xFD, 0xF0,0xFC, 0x8B,0x19, 0xD0,0xF8,
      0xE4,0xF4, 0xC4,0xF4, 0x8F,0x01,0x20, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    assert(RtlApuWriteWaitEcho(&cpu, APUI00, 0xEF, false));
    assert(apu->ram[0x20] == 1 && "startup echo must come from executing the SPC driver");
    assert(apu->portClock >= 307200 && apu->portClock < 400000);
    assert(apu->outPorts[0] == 0xEF && cpu.open_bus == 0xEF);
  } else if (!strcmp(argv[1], "cleared-command")) {
    /* ISSD's SFX acknowledgement ($0E3F) clears BOTH input ports via
     * CONTROL=$11 while the CPU is trying to send voice command $F0. */
    const uint8_t program[] = {
      0xE4,0xF4, 0xC4,0xF4, 0x8F,0x11,0xF1,
      0xE4,0xF5, 0x68,0xF0, 0xD0,0xFA,
      0x8F,0x01,0x20, 0xC4,0xF5, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    apu_writePortNow(apu, 0, 0x18);
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0xF0, false));
    assert(apu->ram[0x20] == 1 && "SPC must actually receive the voice command");
    assert(apu->portClock < 1024 && "normal handshake must not hit timeout");
    assert(cpu.open_bus == 0xF0);
  } else if (!strcmp(argv[1], "queued-release")) {
    /* The voice driver ($0AA8) must observe zero between $F0 and $CC.
     * A pending CPU write is a timed bus event, not just its final value. */
    const uint8_t program[] = {
      0xEB,0xF5, 0xD0,0xFC, 0xCB,0xF5, 0x8F,0x01,0x20,
      0xE4,0xF5, 0x68,0xCC, 0xD0,0xFA,
      0x8F,0x01,0x21, 0xC4,0xF5, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    apu_writePortNow(apu, 1, 0xF0);
    apu->outPorts[1] = 0xF0;
    assert(apu_schedulePortWrite(apu, 1, 0, 100));
    guest_cycle = 200;
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0xCC, false));
    assert(apu->ram[0x20] == 1 && "SPC must see the queued release");
    assert(apu->ram[0x21] == 1 && "SPC must actually receive the next command");
    assert(apu->portClock < 1024);
  } else if (!strcmp(argv[1], "post-echo-clear")) {
    const uint8_t program[] = {
      0xE4,0xF5, 0xC4,0xF5, 0x8F,0x11,0xF1, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0xF0, false));
    assert(apu->outPorts[1] == 0xF0);
    assert(apu->inPorts[1] == 0 && "do not resend an acknowledged command");
    assert(apu->portClock < 1024);
  } else if (!strcmp(argv[1], "pending-release")) {
    /* The driver echoes a token then waits for the CPU to release port 1 to
     * zero before accepting the next command. The later immediate command
     * write must let the SPC observe the zero release first. */
    const uint8_t program[] = {
      0xE4,0xF5, 0x68,0x11, 0xD0,0xFA, 0xC4,0xF5,  /* wait/echo $11 */
      0xEB,0xF5, 0xD0,0xFC,                        /* wait for zero */
      0x8F,0x01,0x20,                              /* mark zero observed */
      0xE4,0xF5, 0x68,0xCC, 0xD0,0xFA, 0xC4,0xF5,  /* wait/echo $CC */
      0x8F,0x01,0x21, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0x11, false));
    assert(apu->outPorts[1] == 0x11);
    apu_writePortNow(apu, 1, 0);  /* CPU release, before next command */
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0xCC, false));
    assert(apu->ram[0x20] == 1 && "SPC must observe the zero release");
    assert(apu->ram[0x21] == 1 && "SPC must receive the next command");
    assert(apu->outPorts[1] == 0xCC && cpu.open_bus == 0xCC);
    assert(apu->portClock < 1024);
  } else if (!strcmp(argv[1], "settle-full-window")) {
    /* After the echo the SPC still has to retire its acknowledge. Here it
     * polls the port a few times (a backward branch right after a port read,
     * which looks like an idle poll loop) before the side effect lands.
     * Ending the settle at the first such branch let the guest send its next
     * command too early: the real game then timed out waiting for echoes
     * (voice commentary never played, crowd looped, multi-second freezes). */
    const uint8_t program[] = {
      0xE4,0xF5, 0xC4,0xF5,                        /* echo the token */
      0x8D,0x03,                                   /* mov y,#3 */
      0xE4,0xF5, 0xDC, 0xD0,0xFB,                  /* poll x3: read, dec y, bne */
      0x8F,0x01,0x20, 0x2F,0xFE,                   /* side effect, then park */
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    assert(RtlApuWriteWaitEcho(&cpu, APUI01, 0x77, false));
    assert(apu->outPorts[1] == 0x77);
    assert(apu->ram[0x20] == 1 &&
           "post-echo settle must run its whole window");
  } else if (!strcmp(argv[1], "catch-up")) {
    /* Blocking handshakes can advance the SPC past the current guest
     * timestamp. A later scheduled port write must not rebase the
     * guest->SPC mapping upward, which would make that surplus permanent
     * instead of letting frame-boundary sync catch up over later frames. */
    apu->portClock = 100;
    assert(apu_schedulePortWrite(apu, 0, 0x11, 100));
    assert(apu->portGuestAnchor == 100 && apu->portTargetAnchor == 100);
    for (int i = 0; i < 900; i++) apu_cycle(apu);
    assert(apu->portClock == 1000);
    assert(apu_schedulePortWrite(apu, 0, 0x22, 150));
    assert(apu->portGuestAnchor == 100 && apu->portTargetAnchor == 100);
    assert(apu_runToGuestCycle(apu, 200, 1u << 20));
    assert(apu->portClock >= 1000 && apu->portClock < 1010);
    assert(apu_runToGuestCycle(apu, 2100, 1u << 20));
    assert(apu->portClock >= 2100 && apu->portClock < 2110);
  } else {
    assert(!strcmp(argv[1], "word-echo") || !strcmp(argv[1], "cleared-word"));
    /* Preserve word acknowledgements and high-byte open bus semantics. */
    const uint8_t program[] = {
      0x8F,0x11,0xF1, /* Clear both bytes before polling them. */
      0xE4,0xF4, 0x68,0x34, 0xD0,0xFA,
      0xE4,0xF5, 0x68,0x12, 0xD0,0xFA,
      0xE4,0xF4, 0xC4,0xF4, 0xE4,0xF5, 0xC4,0xF5, 0x2F,0xFE,
    };
    memcpy(apu->ram + 0x200, program, sizeof(program));
    if (!strcmp(argv[1], "word-echo")) apu->spc->pc += 3;
    assert(RtlApuWriteWaitEcho(&cpu, APUI00, 0x1234, true));
    assert(apu->outPorts[0] == 0x34 && apu->outPorts[1] == 0x12);
    assert(cpu.open_bus == 0x12 && apu->portClock < 1024);
  }
  apu_free(apu);
  return 0;
}
