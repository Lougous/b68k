#include <stdint.h>
#include <stdio.h>

#define MFP_SYS_TIMER_PERIOD_NS   (4*1000*1000)  // 4 ms
#define MFP_CLOCK_TIMER_PERIOD_NS (1*1000*1000)  // 1 ms

uint8_t mfp_sys_irq = 0;
uint8_t mfp_hi_irq = 0;

uint8_t _mfp_reg = 0;
uint8_t _mfp_SYSCFG = 0x20;   // bootstrap
uint8_t _mfp_SYSSTS = 0;      // bootstrap
uint8_t _mfp_IRQCFG = 0;
uint8_t _mfp_IRQSTS = 0;
uint8_t _mfp_UART_STS = 0x80;

uint8_t _mfp_rxbuf[256];
uint8_t _mfp_rxbwp = 0;
uint8_t _mfp_rxbrp = 0;

int _mfp_sys_timer = 0;

int _mfp_clock_timer = 0;
int _mfp_tx_timer_ns = 0;

#define IRQ_RTC_MASK   0x01
#define IRQ_KBD_MASK   0x02
#define IRQ_MS_MASK    0x04
#define IRQ_UART_MASK  0x08

extern void unexpected_access(char *info);

void mfp_uart_in(char c)
{
  uint8_t wnext = _mfp_rxbwp + 1;

  if (wnext == _mfp_rxbrp) {
    unexpected_access("MFP UART RX overflow");
    return;
  }

  _mfp_rxbuf[_mfp_rxbwp++] = c;

  if (_mfp_IRQCFG & IRQ_UART_MASK) {
    _mfp_IRQSTS |= IRQ_UART_MASK;
    mfp_hi_irq = 1;
  }
}

uint8_t mfp_access (uint32_t address, uint8_t write, uint8_t value)
{
  if (address & 1) {
    // address register
    if (!write) {
	return _mfp_reg;
      } else {
	_mfp_reg = value;
      }
  } else {
    // data register
    switch (_mfp_reg) {
    case 0:  // FLASH_DATA
      unexpected_access("MFP FLASH_DATA");  // should not happen, simulation serial bootstrap
      return 0;
    case 3:  // TICKS
      unexpected_access("MFP TICKS");  // not used
      return 0;
    case 4:  // UART_STS
      if (write) {
	unexpected_access("MFP UART_STS");  // not true
	return 0;
      } else {
	return _mfp_UART_STS;
      }
    case 5:  // UART_DATA
      if (!write) {
	if (_mfp_rxbwp != _mfp_rxbrp) {
	  uint8_t ret = _mfp_rxbuf[_mfp_rxbrp++];

	  if (_mfp_rxbwp == _mfp_rxbrp) {
	    _mfp_IRQSTS &= ~IRQ_UART_MASK;
                            
	    if (_mfp_IRQSTS == 0) {
	      // no more pending interrupts
	      mfp_hi_irq = 0;
	    }
	  }

	  //printf("MFP UART read: '%c'\n", ret);

	  return ret;
	} else {
	  unexpected_access("MFP UART RX underflow");
	  return 0;
	}
      } else {
	if (!(_mfp_UART_STS & 0x80)) {
	  unexpected_access("MFP UART TX overflow");
	  return 0;
	}
	
	putchar(value);
	fflush(stdout);
	_mfp_UART_STS &= ~0x80;
	_mfp_tx_timer_ns = 86800;  // 10 bits at 115200
	return 0;
      }
    case 7:  // POST
      if (!write) {
	unexpected_access("MFP POST");  // not true
      } else {
	printf("[MFP] POST %02X\n", value);
      }
      return 0;
    case 12:  // SYSCFG
      if (write) {
	_mfp_SYSCFG = value;

	if (value & 0x40) {
	  // self sys interrupt
	  _mfp_SYSCFG &= ~0x40;
	  _mfp_SYSSTS |= 0x40;
	  mfp_sys_irq = 1;
	  //printf("[MFP] manual assert SYSIRQ\n");
	}
	return 0;
      } else {
	return _mfp_SYSCFG;
      }
    case 13:  // SYSSTS
      if (write) {
	_mfp_SYSSTS &= ~value;

	if (_mfp_SYSSTS == 0) {
	  // no more pending interrupts
	  mfp_sys_irq = 0;
	}
 	return 0;
      } else {
	return _mfp_SYSSTS;
      }
    case 14:  // IRQCFG
      if (write) {
	_mfp_IRQCFG = value;
	return 0;
      }
      else {
	return _mfp_IRQCFG;
      }
    case 15:  // IRQSTS
      if (write) {
	_mfp_IRQSTS &= IRQ_UART_MASK | ~value;

	if (_mfp_IRQSTS == 0) {
	  mfp_hi_irq = 0;
	}
	return 0;
      }
      else {
	return _mfp_IRQSTS;
      }
    default:
      printf("[31m[MFP] bad access register %u[0m", _mfp_reg);
      unexpected_access("MFP");
      return 0;
    }
  }

  return 0;
}

void mfp_update_time (int t_ns)
{
  // UART TX timer
  if (_mfp_tx_timer_ns > 0) {
    _mfp_tx_timer_ns -= t_ns;
    if (_mfp_tx_timer_ns <= 0) {
      _mfp_tx_timer_ns = 0;
      _mfp_UART_STS |= 0x80;
    }
  }

  // system timer
  _mfp_sys_timer += t_ns;
  
  if (_mfp_sys_timer >= MFP_SYS_TIMER_PERIOD_NS) {
    _mfp_sys_timer -= MFP_SYS_TIMER_PERIOD_NS;

    if (_mfp_SYSCFG & 1) {
      // system interrupt enabled
      _mfp_SYSSTS |= 1;
      mfp_sys_irq = 1;
      //printf("[MFP] sys timer asserts SYSIRQ\n");
    }
  }

  // clock timer
  _mfp_clock_timer += t_ns;
  
  if (_mfp_clock_timer >= MFP_CLOCK_TIMER_PERIOD_NS) {
    _mfp_clock_timer -= MFP_CLOCK_TIMER_PERIOD_NS;

    if (_mfp_IRQCFG & IRQ_RTC_MASK) {
      // 
      _mfp_IRQSTS |= IRQ_RTC_MASK;
      mfp_hi_irq = 1;
    }
  }
}

void mfp_info (void)
{
  printf("mfp_sys_irq : %u\n", mfp_sys_irq);
  printf("mfp_hi_irq  : %u\n", mfp_hi_irq);
  printf("_mfp_IRQCFG : %02Xh\n", _mfp_IRQCFG);
  printf("_mfp_IRQSTS : %02Xh\n", _mfp_IRQSTS);
};
  
