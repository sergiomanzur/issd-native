
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>


#include "apu.h"
#include "snes.h"
#include "spc.h"
#include "dsp.h"
#include "../audio_trace.h"

static void apu_drainPortQueue(Apu* apu);

static const uint8_t bootRom[0x40] = {
  0xcd, 0xef, 0xbd, 0xe8, 0x00, 0xc6, 0x1d, 0xd0, 0xfc, 0x8f, 0xaa, 0xf4, 0x8f, 0xbb, 0xf5, 0x78,
  0xcc, 0xf4, 0xd0, 0xfb, 0x2f, 0x19, 0xeb, 0xf4, 0xd0, 0xfc, 0x7e, 0xf4, 0xd0, 0x0b, 0xe4, 0xf5,
  0xcb, 0xf4, 0xd7, 0x00, 0xfc, 0xd0, 0xf3, 0xab, 0x01, 0x10, 0xef, 0x7e, 0xf4, 0x10, 0xeb, 0xba,
  0xf6, 0xda, 0x00, 0xba, 0xf4, 0xc4, 0xf4, 0xdd, 0x5d, 0xd0, 0xdb, 0x1f, 0x00, 0x00, 0xc0, 0xff
};

Apu* apu_init(void) {
  Apu* apu = calloc(1, sizeof(Apu));  /* zero padding: saveload/co-sim hash determinism */
  apu->spc = spc_init(apu);
  apu->dsp = dsp_init(apu->ram);
  g_apu_spc_stats_on = getenv("SNESRECOMP_SPC_STATS") != NULL;
  apu_clearPortQueue(apu);
  return apu;
}

void apu_free(Apu* apu) {
  spc_free(apu->spc);
  dsp_free(apu->dsp);
  free(apu);
}

void apu_reset(Apu* apu) {
  apu->romReadable = true; // before resetting spc, because it reads reset vector from it
  spc_reset(apu->spc);
  dsp_reset(apu->dsp);
  memset(apu->ram, 0, sizeof(apu->ram));
  apu->dspAdr = 0;
  apu->cycles = 0;
  memset(apu->inPorts, 0, sizeof(apu->inPorts));
  memset(apu->outPorts, 0, sizeof(apu->outPorts));
  for(int i = 0; i < 3; i++) {
    apu->timer[i].cycles = 0;
    apu->timer[i].divider = 0;
    apu->timer[i].target = 0;
    apu->timer[i].counter = 0;
    apu->timer[i].enabled = false;
  }
  apu->cpuCyclesLeft = 7;
  apu->portClock = 0;
  apu_clearPortQueue(apu);
}

void apu_clearPortQueue(Apu* apu) {
  apu->portQHead = apu->portQTail = 0;
  apu->portGuestAnchor = 0;
  apu->portTargetAnchor = 0;
  apu->portLastGuest = 0;
  apu->portLastTarget = 0;
  apu->portTimeValid = false;
  memset(apu->inPortPending, 0, sizeof(apu->inPortPending));
  memset(apu->inPortPendingVal, 0, sizeof(apu->inPortPendingVal));
}

int g_apu_spc_stats_on;

void apu_flushPendingPortWrites(Apu* apu) {
  apu_drainPortQueue(apu);
}

void apu_observePendingBeforeWrite(Apu* apu, uint8_t port, uint8_t val,
                                   uint32_t max_cycles) {
  port &= 3;
  if (!apu->inPortPending[port] || apu->inPortPendingVal[port] == val) return;
  uint32_t n = 0;
  while (apu->inPortPending[port] && n++ < max_cycles)
    apu_cycle(apu);
}

void apu_writePortNow(Apu* apu, uint8_t port, uint8_t val) {
  port &= 3;
  apu->inPorts[port] = val;
  apu->inPortPending[port] = 1;
  apu->inPortPendingVal[port] = val;
  apu->portEventSeq++;
  audio_trace_on_cpu_port_apply(port, val);
}

static void apu_applyPortWrite(Apu* apu, const ApuPortWrite *w) {
  apu_writePortNow(apu, w->port, w->val);
}

uint32_t apu_portQueueDepth(const Apu* apu) {
  return apu->portQTail - apu->portQHead;
}

bool apu_schedulePortWrite(Apu* apu, uint8_t port, uint8_t val,
                           uint64_t guest_cycle) {
  if (apu_portQueueDepth(apu) >= APU_PORT_QUEUE_LEN)
    return false;

  /* Establish a correspondence between guest time and wherever the
   * callback-driven SPC is now. If the callback later runs ahead, rebase at
   * the new current point; future guest deltas are still preserved. */
  if (!apu->portTimeValid || guest_cycle < apu->portLastGuest) {
    apu->portGuestAnchor = guest_cycle;
    apu->portTargetAnchor = apu->portClock;
    apu->portTimeValid = true;
  }

  uint64_t target = apu->portTargetAnchor +
                    (guest_cycle - apu->portGuestAnchor);
  if (target < apu->portClock) {
    /* Do not rebase the guest->SPC anchor upward when the SPC is already
     * ahead (e.g. blocking echo handshakes): keep the base schedule so the
     * following regular sync catches up instead of making the jump permanent. */
    target = apu->portClock;
  }
  if (target < apu->portLastTarget)
    target = apu->portLastTarget;

  ApuPortWrite *w = &apu->portQueue[apu->portQTail & (APU_PORT_QUEUE_LEN - 1)];
  w->target_cycle = target;
  w->port = (uint8_t)(port & 3);
  w->val = val;
  apu->portQTail++;
  apu->portLastGuest = guest_cycle;
  apu->portLastTarget = target;
  return true;
}

/* Apply all CPU bus events due before this SPC cycle executes. */
static void apu_drainPortQueue(Apu* apu) {
  while (apu->portQHead != apu->portQTail) {
    ApuPortWrite *w = &apu->portQueue[apu->portQHead & (APU_PORT_QUEUE_LEN - 1)];
    if (w->target_cycle > apu->portClock)
      break;
    apu_applyPortWrite(apu, w);
    apu->portQHead++;
  }
}

bool apu_runUntilPortQueueEmpty(Apu* apu, uint32_t max_cycles) {
  while (apu->portQHead != apu->portQTail) {
    if (max_cycles-- == 0)
      return false;
    apu_cycle(apu);
  }
  return true;
}

bool apu_runToGuestCycle(Apu* apu, uint64_t guest_cycle,
                         uint32_t max_cycles) {
  if (!apu->portTimeValid || guest_cycle < apu->portGuestAnchor)
    return true;

  uint64_t target = apu->portTargetAnchor +
                    (guest_cycle - apu->portGuestAnchor);
  if (target < apu->portLastTarget)
    target = apu->portLastTarget;

  for (;;) {
    bool due_event = false;
    if (apu->portQHead != apu->portQTail) {
      const ApuPortWrite *w =
          &apu->portQueue[apu->portQHead & (APU_PORT_QUEUE_LEN - 1)];
      due_event = w->target_cycle <= target;
    }
    if (apu->portClock >= target && !due_event)
      return true;
    if (max_cycles-- == 0)
      return false;
    apu_cycle(apu);
  }
}

bool apu_waitForTransferReady(Apu* apu, uint8_t request_port,
                              uint8_t request_value, uint32_t max_cycles) {
  for (;;) {
    if (apu->outPorts[0] == 0xaa && apu->outPorts[1] == 0xbb)
      return true;
    if (apu->inPorts[request_port & 3] != request_value)
      apu_writePortNow(apu, request_port, request_value);
    if (max_cycles-- == 0)
      return false;
    apu_cycle(apu);
  }
}

bool apu_finishHleTransfer(Apu* apu, uint16_t final_pc,
                           uint32_t max_cycles) {
  apu_writePortNow(apu, 2, (uint8_t)final_pc);
  apu_writePortNow(apu, 3, (uint8_t)(final_pc >> 8));
  apu_writePortNow(apu, 1, 0);
  apu_writePortNow(apu, 0, 0xcc);
  for (;;) {
    if (apu->outPorts[0] == 0xcc) {
      memset(apu->inPorts, 0, 4);
      return true;
    }
    if (max_cycles-- == 0)
      return false;
    apu_cycle(apu);
  }
}

void apu_saveload(Apu *apu, SaveLoadInfo *sli) {
  /* Preserve the historical serialized prescaler fields (derived from the
   * cycle counter rather than decremented every cycle). */
  apu->timer[0].cycles = (uint8_t)((128u - (apu->cycles & 127u)) & 127u);
  apu->timer[1].cycles = (uint8_t)((128u - (apu->cycles & 127u)) & 127u);
  apu->timer[2].cycles = (uint8_t)((16u - (apu->cycles & 15u)) & 15u);
  sli->func(sli, apu->ram, offsetof(Apu, pad) + 6 - offsetof(Apu, ram));
  dsp_saveload(apu->dsp, sli);
  spc_saveload(apu->spc, sli);
}

extern uint64_t g_spc_pc_histogram[0x10000];
extern int g_spc_pc_max_seen;

static inline __attribute__((always_inline)) void apu_cycle_devices(Apu* apu,
                                                                     uint32_t apu_cyc) {
  // handle DSP and timers; prescaler phases derive from the cycle counter.
  extern uint64_t g_apu_timer0_total_ticks;
  if ((apu_cyc & 15u) == 0) {
    if ((apu_cyc & 31u) == 0) {
      // every 32 cycles
      dsp_cycle(apu->dsp);
    }
    if ((apu_cyc & 127u) == 0) {
      Timer *t0 = &apu->timer[0];
      if (t0->enabled && ++t0->divider == t0->target) {
        t0->divider = 0;
        t0->counter = (uint8_t)((t0->counter + 1) & 0xf);
        g_apu_timer0_total_ticks++;
      }
      Timer *t1 = &apu->timer[1];
      if (t1->enabled && ++t1->divider == t1->target) {
        t1->divider = 0;
        t1->counter = (uint8_t)((t1->counter + 1) & 0xf);
      }
    }
    Timer *t2 = &apu->timer[2];
    if (t2->enabled && ++t2->divider == t2->target) {
      t2->divider = 0;
      t2->counter = (uint8_t)((t2->counter + 1) & 0xf);
    }
  }
}

static inline __attribute__((always_inline)) void apu_cycle_body(Apu* apu) {
  apu_drainPortQueue(apu);
  if(apu->cpuCyclesLeft == 0) {
    if (g_apu_spc_stats_on) {
      /* Sample PC right BEFORE running the opcode - so PC reflects the
       * instruction we're about to execute, not the post-opcode PC. */
      g_spc_pc_histogram[apu->spc->pc]++;
      if (apu->spc->pc > g_spc_pc_max_seen) g_spc_pc_max_seen = apu->spc->pc;
    }
    apu->cpuCyclesLeft = spc_runOpcode(apu->spc);
  }
  apu->cpuCyclesLeft--;

  apu_cycle_devices(apu, apu->cycles);

  apu->cycles++;
  apu->portClock++;
}

/* Precondition: port queue is empty and a new SPC opcode is due this cycle. */
static inline __attribute__((always_inline)) void apu_cycle_opcode_only(Apu* apu) {
  if (g_apu_spc_stats_on) {
    g_spc_pc_histogram[apu->spc->pc]++;
    if (apu->spc->pc > g_spc_pc_max_seen) g_spc_pc_max_seen = apu->spc->pc;
  }
  uint8_t used = (uint8_t)spc_runOpcode(apu->spc);
  apu->cpuCyclesLeft = (uint8_t)(used - 1);
  apu_cycle_devices(apu, apu->cycles);
  apu->cycles++;
  apu->portClock++;
}

void apu_cycle(Apu* apu) {
  apu_cycle_body(apu);
}

/* Fast-forward a run of cycles that cannot touch the queue, execute an
 * opcode, or cross a DSP/timer boundary (all phases divide 16). */
static inline __attribute__((always_inline)) uint32_t apu_skip_idle_cycles(
    Apu* apu, uint32_t budget) {
  uint32_t step = 16u - (apu->cycles & 15u);
  if (step > budget) step = budget;
  if (step > apu->cpuCyclesLeft) step = apu->cpuCyclesLeft;
  apu->cycles += step;
  apu->portClock += step;
  apu->cpuCyclesLeft = (uint8_t)(apu->cpuCyclesLeft - step);
  return step;
}

uint32_t apu_advance_until_port_event(Apu* apu, uint32_t max_cycles) {
  uint32_t seq = apu->portEventSeq;
  uint32_t n = 0;
  while (n < max_cycles) {
    if (apu->portQHead != apu->portQTail) {
      apu_cycle_body(apu);
      n++;
      if (apu->portEventSeq != seq) break;
      continue;
    }
    uint32_t left = apu->cpuCyclesLeft;
    uint32_t cyc = apu->cycles;
    if (left == 0) {
      apu_cycle_opcode_only(apu);
      n++;
      if (apu->portEventSeq != seq) break;
      if (n >= max_cycles) break;
      left = apu->cpuCyclesLeft;
      if (left == 0 || (apu->cycles & 15u) == 0) continue;
      n += apu_skip_idle_cycles(apu, max_cycles - n);
    } else if ((cyc & 15u) == 0) {
      apu_cycle_body(apu);
      n++;
    } else {
      n += apu_skip_idle_cycles(apu, max_cycles - n);
    }
  }
  return n;
}

/* Run exactly `cycles` SPC cycles. Behaviourally identical to calling
 * apu_cycle() that many times, but skips the per-cycle bookkeeping for the
 * stretches between opcode starts and device (DSP/timer) boundaries. Used for
 * the fixed post-echo settle window: it must not stop early, because the SPC
 * needs the full window to retire its acknowledge (clearing input latches,
 * starting the commanded sound) before the guest sends its next command. */
void apu_run_cycles(Apu* apu, uint32_t cycles) {
  uint32_t n = 0;
  while (n < cycles) {
    if (apu->portQHead != apu->portQTail) {
      apu_cycle_body(apu);
      n++;
      continue;
    }
    uint32_t left = apu->cpuCyclesLeft;
    uint32_t cyc = apu->cycles;
    if (left == 0) {
      apu_cycle_opcode_only(apu);
      n++;
      if (n >= cycles) break;
      left = apu->cpuCyclesLeft;
      if (left == 0 || (apu->cycles & 15u) == 0) continue;
      n += apu_skip_idle_cycles(apu, cycles - n);
    } else if ((cyc & 15u) == 0) {
      apu_cycle_body(apu);
      n++;
    } else {
      n += apu_skip_idle_cycles(apu, cycles - n);
    }
  }
}

uint8_t apu_cpuRead(Apu* apu, uint16_t adr) {
  switch(adr) {
    case 0xf0:
    case 0xf1:
    case 0xfa:
    case 0xfb:
    case 0xfc: {
      return 0;
    }
    case 0xf2: {
      return apu->dspAdr;
    }
    case 0xf3: {
      return dsp_read(apu->dsp, apu->dspAdr & 0x7f);
    }
    case 0xf4:
    case 0xf5:
    case 0xf6:
    case 0xf7: {
      uint8_t v = apu->inPorts[adr - 0xf4];
      apu->inPortPending[adr - 0xf4] = 0;
      audio_trace_on_spc_port_read((uint8_t)(adr - 0xf4), v);
#if defined(SNESRECOMP_TRACE) && SNESRECOMP_TRACE
      if (getenv("SNESRECOMP_SPC_PORT_TRACE")) {
        static unsigned long n;
        if (n++ < 2000000)
          fprintf(stderr, "[spcport] pc=%04X port=%d val=%02X clock=%llu q=%u\n",
                  apu->spc->pc, adr - 0xf4, v,
                  (unsigned long long)apu->portClock,
                  (unsigned)(apu->portQTail - apu->portQHead));
      }
#endif
      return v;
    }
    case 0xf8:
    case 0xf9: {
      return apu->inPorts[adr - 0xf4];
    }
    case 0xfd:
    case 0xfe:
    case 0xff: {
      uint8_t ret = apu->timer[adr - 0xfd].counter;
      apu->timer[adr - 0xfd].counter = 0;
      return ret;
    }
  }
  if(apu->romReadable && adr >= 0xffc0) {
    return bootRom[adr - 0xffc0];
  }
  return apu->ram[adr];
}

/* Diagnostic counters: track SPC writes to specific addresses so we
 * can see whether the engine is touching outPorts at all. */
uint64_t g_spc_write_counts[0x100] = {0};

/* SPC PC histogram. Sampled once per apu_cycle that starts a new
 * opcode. Lets us answer "which PCs does the SPC spend time in?" */
uint64_t g_spc_pc_histogram[0x10000] = {0};
int g_spc_pc_max_seen = 0;
/* Per-value count for outPorts $F4-$F7. Index = (port_idx * 256) + val. */
uint64_t g_spc_outport_value_counts[4 * 256] = {0};
/* Last 32 outPort writes as a ring buffer: [adr, val] pairs. */
typedef struct { uint8_t adr; uint8_t val; } SpcWriteRec;
SpcWriteRec g_spc_recent_outport_writes[32];
int g_spc_recent_outport_idx = 0;

void apu_cpuWrite(Apu* apu, uint16_t adr, uint8_t val) {
  if (g_apu_spc_stats_on && adr < 0x100) g_spc_write_counts[adr]++;
  if (g_apu_spc_stats_on && adr >= 0xF4 && adr <= 0xF7) {
    int port = adr - 0xF4;
    g_spc_outport_value_counts[port * 256 + val]++;
    int i = g_spc_recent_outport_idx++ & 31;
    g_spc_recent_outport_writes[i].adr = (uint8_t)adr;
    g_spc_recent_outport_writes[i].val = val;
  }
  switch(adr) {
    case 0xf0: {
      break; // test register
    }
    case 0xf1: {
      for(int i = 0; i < 3; i++) {
        if(!apu->timer[i].enabled && (val & (1 << i))) {
          apu->timer[i].divider = 0;
          apu->timer[i].counter = 0;
        }
        apu->timer[i].enabled = val & (1 << i);
      }
      if(val & 0x10) {
        apu->inPorts[0] = 0;
        apu->inPorts[1] = 0;
        apu->inPortPending[0] = 0;
        apu->inPortPending[1] = 0;
        apu->portEventSeq++;
      }
      if(val & 0x20) {
        apu->inPorts[2] = 0;
        apu->inPorts[3] = 0;
        apu->inPortPending[2] = 0;
        apu->inPortPending[3] = 0;
        apu->portEventSeq++;
      }
      apu->romReadable = val & 0x80;
      break;
    }
    case 0xf2: {
      apu->dspAdr = val;
      break;
    }
    case 0xf3: {
      if(apu->dspAdr < 0x80) dsp_write(apu->dsp, apu->dspAdr, val);
      break;
    }
    case 0xf4:
    case 0xf5:
    case 0xf6:
    case 0xf7: {
      audio_trace_on_spc_port_write((uint8_t)(adr - 0xf4), val);
      apu->outPorts[adr - 0xf4] = val;
      apu->outPortSeq++;
      apu->portEventSeq++;
      break;
    }
    case 0xf8:
    case 0xf9: {
      apu->inPorts[adr - 0xf4] = val;
      break;
    }
    case 0xfa:
    case 0xfb:
    case 0xfc: {
      apu->timer[adr - 0xfa].target = val;
      break;
    }
  }
#if defined(SNESRECOMP_TRACE) && SNESRECOMP_TRACE
  if ((adr >= 0x0200 && adr < 0x02c0) || (adr >= 0x3900 && adr < 0x3c00)) {
    if (getenv("SNESRECOMP_RAMWRITE_TRACE")) {
      static unsigned long n;
      if (n++ < 4000000)
        fprintf(stderr, "[ramw] pc=%04X adr=%04X val=%02X\n", apu->spc->pc, adr, val);
    }
  }
#endif
  apu->ram[adr] = val;
}
