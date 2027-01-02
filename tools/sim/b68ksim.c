#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <poll.h>
#include <signal.h>

#include "m68kconf.h"
#include "Musashi/m68k.h"

#define CPU_CLK_PER_NS  50

// number of breakpoints
#define BP_MAX  8

// execution trace
#undef BUS_TRACE
//#define BUS_TRACE

typedef enum {
    M68K_READ = 0,
    M68K_WRITE = 1
} m68k_access_t;

typedef enum {
    M68K_SIZE_8 = 8,
    M68K_SIZE_16 = 16,
    M68K_SIZE_32 = 32
} m68k_size_t;

uint8_t _memory[8*1024*1024];
volatile uint8_t _simu_halted = 0;
uint8_t _current_irq_level = 0;


//#define RESERVED_KERNEL_RO 0x20000
#define RESERVED_KERNEL_RO 0x10000

void show_registers (void)
{
  printf(" d0=%08Xh    a0=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D0), m68k_get_reg(NULL, M68K_REG_A0));
  printf(" d1=%08Xh    a1=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D1), m68k_get_reg(NULL, M68K_REG_A1));
  printf(" d2=%08Xh    a2=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D2), m68k_get_reg(NULL, M68K_REG_A2));
  printf(" d3=%08Xh    a3=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D3), m68k_get_reg(NULL, M68K_REG_A3));
  printf(" d4=%08Xh    a4=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D4), m68k_get_reg(NULL, M68K_REG_A4));
  printf(" d5=%08Xh    a5=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D5), m68k_get_reg(NULL, M68K_REG_A5));
  printf(" d6=%08Xh    a6=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D6), m68k_get_reg(NULL, M68K_REG_A6));
  printf(" d7=%08Xh    sp=%08Xh\n", m68k_get_reg(NULL, M68K_REG_D7), m68k_get_reg(NULL, M68K_REG_A7));
  printf(" pc=%08Xh    sr=%04Xh\n", m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
  printf("  IRQ level: %u\n", _current_irq_level);
}

void illegal_access (char *info)
{
  printf("[31millegal access (%s)[0m\n", info);
  _simu_halted = 1;
}

void unexpected_access (char *info)
{
  printf("[31munexpected access (%s)[0m\n", info);
  _simu_halted = 1;
}

void CHECK_ACCESS_ALIGNED16(uint32_t address)
{
  if (address & 1) {
    printf("[31mmisaligned access[0m\n");
    _simu_halted = 1;
  }
}

const char * const fcstr[] = {
  "??",
  "user data",
  "user program",
  "??",
  "??",
  "Supervisor Data",
  "Supervisor Program",
  "CPU Space"
};

#define FC_USER_DATA           1
#define FC_USER_PROGRAM        2
#define FC_SUPERVISOR_DATA     5
#define FC_SUPERVISOR_PROGRAM  6
#define FC_CPU_SPACE           7

// MFP
extern uint8_t mfp_access (uint32_t address, uint8_t write, uint8_t value);
extern void mfp_update_time (int t_ns);
extern void mfp_uart_in (char c);
extern void mfp_info (void);
extern uint8_t mfp_sys_irq;
extern uint8_t mfp_hi_irq;

// AV
extern uint8_t av_access (uint32_t address, uint8_t write, uint8_t value);

// IO
extern int io_init (char *sda, char *sdb);
extern uint8_t io_access (uint32_t address, uint8_t write, uint8_t value);
extern void io_update_time (int t_ns);
extern uint8_t io_irq;

// other functions
extern void md (int wsize, uint32_t base, int len);

/* External bus interface implemented by the caller.
 * fc packs FC2..FC0 in bits 2..0:
 *   1 = User Data,       2 = User Program
 *   5 = Supervisor Data, 6 = Supervisor Program
 *   7 = CPU Space / Interrupt Acknowledge
 * For reads, return the value zero-extended in the low `size` bits.
 * For writes, `value` carries the data in the low `size` bits.
 */
uint32_t m68k_mem_access(
    m68k_access_t type,
    uint8_t fc,
    uint32_t address,
    m68k_size_t size,
    uint32_t value
)
{
  address &= 0x00FFFFFF;

#ifdef BUS_TRACE
  printf(" = %06X[%2u] %c  (%s)\n", address, size, type == M68K_READ?'R':'W', fcstr[fc]);
#endif
  
  if (address < sizeof(_memory)) {
    // RAM
    int access_ok = 0;
    
    if (type == M68K_READ) {
      if (fc == FC_SUPERVISOR_PROGRAM || fc == FC_SUPERVISOR_DATA) {
	// supervisor data/instruction
	access_ok = 1;
      }

      if (fc == FC_USER_PROGRAM || fc == FC_USER_DATA) {
	// supervisor data/instruction
	access_ok = 1;
      }

      if (!access_ok) {
	printf("[31msimulation halted by illegal memory access (%08X, %s)[0m\n", address, fcstr[fc]);
	_simu_halted = 1;
      }
	
      if (size == M68K_SIZE_8) {
	return _memory[address];
      } else if (size == M68K_SIZE_16) {
	CHECK_ACCESS_ALIGNED16(address);
	uint16_t w = _memory[address];
	return (w << 8) + _memory[address+1];
      } else {
	CHECK_ACCESS_ALIGNED16(address);
	uint32_t l = _memory[address];
	l = (l << 8) + _memory[address+1];
	l = (l << 8) + _memory[address+2];
	return (l << 8) + _memory[address+3];
      }
    } else {
      // write
      if (fc == FC_SUPERVISOR_DATA || fc == FC_USER_DATA) {
	if (address < RESERVED_KERNEL_RO) {
	  printf("[31mwrite to kernel RO memory (%08X)[0m\n", address);
	} else {
	  access_ok = 1;
	}
      }

      if (!access_ok) {
	printf("[31msimulation halted by illegal memory access (%08X, %s)[0m\n", address, fcstr[fc]);
	_simu_halted = 1;
      }
	
      if (size == M68K_SIZE_8) {
	_memory[address] = value;
      } else if (size == M68K_SIZE_16) {
	CHECK_ACCESS_ALIGNED16(address);
	_memory[address]   = (value >> 8);
	_memory[address+1] = value;
      } else {
	CHECK_ACCESS_ALIGNED16(address);
	_memory[address]   = (value >> 24);
	_memory[address+1] = (value >> 16);
	_memory[address+2] = (value >> 8);
	_memory[address+3] = value;
      }
    }
  } else if (address < 0x800000) {
    printf("[31msimulation halted by illegal memory access (%08X, %s)[0m\n", address, fcstr[fc]);
    _simu_halted = 1; 
  } else if (address < 0xF00000) {
    // DO NOT USE
    illegal_access("reserved area");
  } else if (address < 0xF20000) {
    // MFP
    if (fc != FC_SUPERVISOR_DATA) illegal_access("MFP bad FC");
    if (address & 0x01fffe) unexpected_access("MFP address mask");  // not true but design guideline
    if (size != M68K_SIZE_8) illegal_access("MFP access size");  // not true

    return mfp_access(address, type == M68K_WRITE, value);
  } else if (address < 0xF40000) {
    // J9
    illegal_access("J9");
  } else if (address < 0xF60000) {
    // J11
    if (fc != FC_SUPERVISOR_DATA) illegal_access("IO bad FC");
    if (address & 0x01fffe) unexpected_access("IO address mask");  // not true but design guideline
    if (size != M68K_SIZE_8) illegal_access("IO access size");  // not true

    return io_access(address, type == M68K_WRITE, value);
  } else if (address < 0xF80000) {
    // DO NOT USE
    illegal_access("DO NOT USE");
  } else if (address < 0xFA0000) {
    // J10 - AV board
    if (fc != FC_SUPERVISOR_DATA) illegal_access("AV bad FC");

    if (size == M68K_SIZE_8) {
      return av_access(address, type == M68K_WRITE, value);
    } else if (size == M68K_SIZE_16) {
      uint16_t ret = av_access(address, type == M68K_WRITE, value >> 8);
      ret = (ret << 8) + av_access(address+1, type == M68K_WRITE, value);
      return ret;
    } else {
      uint32_t ret = av_access(address, type == M68K_WRITE, value >> 24);
      ret = (ret << 8) + av_access(address+1, type == M68K_WRITE, value >> 16);
      ret = (ret << 8) + av_access(address+2, type == M68K_WRITE, value >> 8);
      ret = (ret << 8) + av_access(address+3, type == M68K_WRITE, value);
      return ret;
    }
  } else if (address < 0xFC0000) {
    // DO NOT USE
    illegal_access("DO NOT USE");
  } else if (address < 0xFE0000) {
    // J8
    illegal_access("J8");
  } else {
    // PMMU
    illegal_access("PMMU");
  }

  return 0;
}

////////////////////////////////////////////////////////////////////////////////
// get FC value 
////////////////////////////////////////////////////////////////////////////////
static uint8_t current_fc = 6;                                              

void my_m68k_set_fc(unsigned int new_fc) {

  current_fc = (uint8_t)(new_fc & 0x07u);                                 
}           

////////////////////////////////////////////////////////////////////////////////
// wrap to a single memory access function
////////////////////////////////////////////////////////////////////////////////
unsigned int m68k_read_memory_8(unsigned int address) {
    return m68k_mem_access(M68K_READ, current_fc, address & 0x00FFFFFFu, M68K_SIZE_8, 0u) & 0xFFu;
}

unsigned int m68k_read_memory_16(unsigned int address) {
    return m68k_mem_access(M68K_READ, current_fc, address & 0x00FFFFFFu, M68K_SIZE_16, 0u) & 0xFFFFu;
}

unsigned int m68k_read_memory_32(unsigned int address) {
    return m68k_mem_access(M68K_READ, current_fc, address & 0x00FFFFFFu, M68K_SIZE_32, 0u);
}

void m68k_write_memory_8(unsigned int address, unsigned int value) {
    (void)m68k_mem_access(M68K_WRITE, current_fc, address & 0x00FFFFFFu, M68K_SIZE_8, value & 0xFFu);
}

void m68k_write_memory_16(unsigned int address, unsigned int value) {
    (void)m68k_mem_access(M68K_WRITE, current_fc, address & 0x00FFFFFFu, M68K_SIZE_16, value & 0xFFFFu);
}

void m68k_write_memory_32(unsigned int address, unsigned int value) {
    (void)m68k_mem_access(M68K_WRITE, current_fc, address & 0x00FFFFFFu, M68K_SIZE_32, value);
}

typedef struct { uint8_t enable; uint32_t addr; } bp_t;

bp_t breakpoints[BP_MAX];

int simu_step ()
{
  int now_ns = CPU_CLK_PER_NS*m68k_cycles_run();
  mfp_update_time(now_ns);
  io_update_time(now_ns);

  // resolve/encode IRQ
  uint8_t irq_level = 0;
  
  if (mfp_hi_irq) {
    irq_level = 6;
  } else if (io_irq) {
    irq_level = 2; // IO UART
  } else if (mfp_sys_irq) {
    irq_level = 1; // MFP sys
  }

  //  if (irq_level != _current_irq_level) {
    //printf("[SIM] IRQ level %u\n", irq_level);
    _current_irq_level = irq_level;
    m68k_set_irq(irq_level);
    //  }
  
  m68k_execute(1);
  uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC);

  int stop = 0;
  int i;
  
  for (i = 0; i < BP_MAX; i++) {
    if (breakpoints[i].enable && pc == breakpoints[i].addr) {
      printf("[31mstopped at breakpoint #%u[0m\n", i);
      stop = 1;
    }
  }
  
  if (stop) return 0;
  
  if (_simu_halted) return 0;

  // stop if any char received
  struct pollfd pfd = {
    .fd = fileno(stdin),
    .events = POLLIN,
    .revents = 0
  };

  int ret = poll(&pfd, 1, 0);

  if ((ret > 0) && (pfd.revents & POLLIN)) {
    char out;
    read(fileno(stdin), &out, 1);
    
    mfp_uart_in(out);
  }
  
  return 1;
}

int usage (char *msg)
{
  if (msg) {
    printf("error: %s\n", msg);
  }

  printf("usage:\nb68ksim [OPTIONS] mif\n");
  printf("  mif     : binary memory initialization file, to load at address 0\n");
  printf("  OPTIONS :\n");
  printf("    --sda filename\n");
  printf("      use filename binary image as disk mounted to IO board SD card A\n");
  printf("    --sdb filename\n");
  printf("      use filename binary image as disk mounted to IO board SD card B\n");

  return 0;
}

void int_handler (int dummy)
{
  _simu_halted = 1;
}

int main (int argc, char *argv[])
{
  char *mif = NULL;
  char *sda = NULL;
  char *sdb = NULL;

#define SHIFT()  argc--; argv++;

  SHIFT();  // exec name
  
  while (argc) {
    if (strcmp(*argv, "--sda") == 0) {
      SHIFT();

      if (!argc || *argv[0] == '-') {
	return usage("--sda: missing argument");
      }

      sda = *argv;
      SHIFT();
    } else if (strcmp(*argv, "--sdb") == 0) {
      SHIFT();

      if (!argc || *argv[0] == '-') {
	return usage("--sdb: missing argument");
      }

      sdb = *argv;
      SHIFT();
    } else if (*argv[0] == '-') {
      return usage("wrong option");
    } else {
      // MIF
      if (mif) {
	return usage("can specify one MIF only");
      }
      
      mif = *argv;
      SHIFT();
    }
  }

  if (!mif) {
    return usage("missing MIF file");
  }
  
  printf("RAM size: %lu bytes\n", sizeof(_memory));

  // load MIF
  int fd = open(mif, O_RDONLY);

  if (fd <= 0) {
    printf("error: %s: cannot open file\n", mif);
    return -1;
  }

  off_t size = lseek(fd, 0, SEEK_END);
  printf("%s: %lu bytes\n", mif, size);

  if (size > sizeof(_memory)) {
    printf("error: file is bigger than memory\n");
    return -1;
  }

  lseek(fd, 0, SEEK_SET);

  read(fd, _memory, size);
  
  //  M68K_SET_FC_CALLBACK(my_m68k_set_fc);

  if (io_init(sda, sdb) < 0) return -1;
  
  printf("starting CPU...\n");
  m68k_init();
  m68k_set_cpu_type(M68K_CPU_TYPE_68000);
  m68k_pulse_reset();

  char buf[128];

  memset(breakpoints, 0, sizeof(breakpoints));

  // catch ctrl-c
  signal(SIGINT, int_handler);
  
  while (1) {
    uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC);

    _simu_halted = 0;
    
    printf("[32m[%06X][0m ", pc);
    fflush(stdout);
    fgets(buf, sizeof(buf), stdin);

    if (buf[0] == '\n') {
      simu_step();
    } else if (buf[0] == 'r') {
      show_registers();
    } else if (buf[0] == '!') {
      char *pc = buf+1;

      while (*pc) mfp_uart_in(*pc++);
    } else if (buf[0] == 'c') {
      while (simu_step());
    } else if (buf[0] == '+') {
      uint32_t nbiter;
      if (sscanf(buf+1, "%X", &nbiter) != 1) {
	printf("what?\n");
	continue;
      } else {
	while (nbiter--)
	  {
	    if (!simu_step()) break;
	  }
      }
    } else if (buf[0] == 'd') {
      if (buf[1] == '\n') {
	// delete all
	int i;

	for (i = 0; i < BP_MAX; i++) {
	  breakpoints[i].enable = 0;
	}
      } else {
	uint32_t bp;
	if (sscanf(buf+1, "%u", &bp) != 1) {
	  printf("what?\n");
	  continue;
	} else {
	  if (bp < BP_MAX) breakpoints[bp].enable = 0;
	}
      }
    } else if (buf[0] == 'i') {
	int i;

	for (i = 0; i < BP_MAX; i++) {
	  if (breakpoints[i].enable) {
	    printf("#%u %X\n", i, breakpoints[i].addr);
	  }
	}

    } else if (buf[0] == 'b') {
      uint32_t baddr;
      
      if (buf[1] == '\n') {
	// break here
	baddr = m68k_get_reg(NULL, M68K_REG_PC);
      } else {	
	if (sscanf(buf+1, "%X", &baddr) != 1) {
	  printf("what?\n");
	  continue;
	}
      }

      int i;

      for (i = 0; i < BP_MAX; i++) {
	if (breakpoints[i].enable == 0) {
	  breakpoints[i].enable = 1;
	  breakpoints[i].addr   = baddr;
	  break;
	}
      }

      if (i == BP_MAX) {
	printf("cannot add breakpoint, all slots used\n");
      }
    } else if (buf[0] == 'm') {
      uint32_t maddr;
      uint8_t size;
      
      if (buf[1] == '\n') {
	break;
      } else if (buf[1] == 'b') {
	size = 1;
      } else if (buf[1] == 'w') {
	size = 2;
      } else if (buf[1] == 'l') {
	size = 4;
      } else {
	printf("what?\n");
	continue;
      }

      int len;
      char reg[3] = { 0 };
      int n = sscanf(buf+2, "%%%c%c %u", &reg[0], &reg[1], &len);

      if (n > 0) {
	if (! strcmp(reg, "a0")) maddr = m68k_get_reg(NULL, M68K_REG_A0);
	else if (! strcmp(reg, "a1")) maddr = m68k_get_reg(NULL, M68K_REG_A1);
	else if (! strcmp(reg, "a2")) maddr = m68k_get_reg(NULL, M68K_REG_A2);
	else if (! strcmp(reg, "a3")) maddr = m68k_get_reg(NULL, M68K_REG_A3);
	else if (! strcmp(reg, "a4")) maddr = m68k_get_reg(NULL, M68K_REG_A4);
	else if (! strcmp(reg, "a5")) maddr = m68k_get_reg(NULL, M68K_REG_A5);
	else if (! strcmp(reg, "a6")) maddr = m68k_get_reg(NULL, M68K_REG_A6);
	else if (! strcmp(reg, "sp")) maddr = m68k_get_reg(NULL, M68K_REG_SP);
	else if (! strcmp(reg, "d0")) maddr = m68k_get_reg(NULL, M68K_REG_D0);
	else if (! strcmp(reg, "d1")) maddr = m68k_get_reg(NULL, M68K_REG_D1);
	else if (! strcmp(reg, "d2")) maddr = m68k_get_reg(NULL, M68K_REG_D2);
	else if (! strcmp(reg, "d3")) maddr = m68k_get_reg(NULL, M68K_REG_D3);
	else if (! strcmp(reg, "d4")) maddr = m68k_get_reg(NULL, M68K_REG_D4);
	else if (! strcmp(reg, "d5")) maddr = m68k_get_reg(NULL, M68K_REG_D5);
	else if (! strcmp(reg, "d6")) maddr = m68k_get_reg(NULL, M68K_REG_D6);
	else if (! strcmp(reg, "d7")) maddr = m68k_get_reg(NULL, M68K_REG_D7);
	else {
	  printf("what?\n");
	  continue;
	}
      } else {
	n = sscanf(buf+2, "%X %u", &maddr, &len);
      
	if (n < 1) {
	  printf("what?\n");
	  break;
	}
      }

      if (n < 2) len = 64;

      md(size, maddr, len);
      
    } else if (buf[0] == '?') {
      mfp_info();
    } else if (buf[0] == 'q') {
      printf("Quit ? (y/[n]) ");
      fflush(stdout);
      if (getchar() == 'y') break;
    } else {
      printf("what?\n");
    }
      
      
  }

  return 0;
}
