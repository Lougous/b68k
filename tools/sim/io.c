#include <stdint.h>
#include <stdio.h>
#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <poll.h>

#include "sd.h"

#define UART_DEVICE  "/tmp/ttyV1"

uint8_t io_irq = 0;
sd_handle_t _io_sda = SD_HANDLE_NONE;
sd_handle_t _io_sdb = SD_HANDLE_NONE;

////////////////////////////////////////////////////////////////////////////////
// serial port management
////////////////////////////////////////////////////////////////////////////////
struct termios tio;
int _tty_fd;

static int _serial_init(char *dev) {

  _tty_fd=open(dev, O_RDWR | O_NOCTTY);

  if (_tty_fd == -1) {
    printf("[IO] failed to open serial port device: %s\n", dev);
    return -1;
  }
  
  memset(&tio,0,sizeof(tio));
  tio.c_iflag=0;  //IGNBRK; //
  tio.c_oflag=0;
  tio.c_cflag=CS8|CREAD|CLOCAL;
  tio.c_lflag=0;
  tio.c_cc[VMIN]=0;
  tio.c_cc[VTIME]=5;
  
  cfsetospeed(&tio,B115200);            // 115200 baud
  cfsetispeed(&tio,B115200);            // 115200 baud
  //cfsetospeed(&tio,B9600);
  //cfsetispeed(&tio,B9600);
  
  if (tcsetattr(_tty_fd,TCSANOW,&tio) == -1) {
    printf("[IO] failed to configure serial port\n");
    return -1;
  }

  return 0;
}

static void _send_char (uint8_t c)
{
  int nb = write(_tty_fd, &c, 1);

  if (nb != 1) {
    printf("[IO] error: UART nb sent is not 1 (%d)\n", nb);
  }  
}

////////////////////////////////////////////////////////////////////////////////
// 
////////////////////////////////////////////////////////////////////////////////
#define B68K_IO_SPI_SEL_PSX0    (0 << 3)
#define B68K_IO_SPI_SEL_PSX1    (1 << 3)
#define B68K_IO_SPI_SEL_PSX2    (2 << 3)
#define B68K_IO_SPI_SEL_PSX3    (3 << 3)
#define B68K_IO_SPI_SEL_SDA     (4 << 3)
#define B68K_IO_SPI_SEL_SDB     (5 << 3)
#define B68K_IO_SPI_SEL_SPARE   (6 << 3)
#define B68K_IO_SPI_SEL_NONE    (7 << 3)

uint8_t _io_reg      = 0;
uint8_t _io_SPI_SEL  = B68K_IO_SPI_SEL_NONE;
uint8_t _io_SPI_CTRL = 0;
uint8_t _io_UART_STS = 0x80;
uint8_t _io_IRQCFG   = 0;
uint8_t _io_IRQSTS   = 0;

int _io_tx_timer_ns = 0;

uint8_t _io_uart_rb[256];
uint8_t _io_uart_rb_wp = 0;
uint8_t _io_uart_rb_rp = 0;

extern void unexpected_access(char *info);

uint8_t io_access (uint32_t address, uint8_t write, uint8_t value)
{
  if (address & 1) {
    // address register
    if (!write) {
	return _io_reg;
      } else {
	_io_reg = value;
      }
  } else {
    // data register
    switch (_io_reg) {
    case 0:  // SPI_SEL
      if (!write) {
	return _io_SPI_SEL & 0x38;
      } else {
	if ((_io_SPI_SEL & 0x38) != (value & 0x38)) {
	  switch (_io_SPI_SEL & 0x38) {
	  case B68K_IO_SPI_SEL_SDA:
	    sd_deselect(_io_sda);
	    break;
	  case B68K_IO_SPI_SEL_SDB:
	    sd_deselect(_io_sdb);
	    break;
	  case B68K_IO_SPI_SEL_NONE:
	    break;
	  default:
	    printf("[31m[IO] device deselection not supported: %02Xh[0m\n", _io_SPI_SEL);
	    break;
	  }

	  _io_SPI_SEL = value & 0x38;

	  switch (_io_SPI_SEL & 0x38) {
	  case B68K_IO_SPI_SEL_SDA:
	    sd_select(_io_sda);
	    break;
	  case B68K_IO_SPI_SEL_SDB:
	    sd_select(_io_sdb);
	    break;
	  case B68K_IO_SPI_SEL_NONE:
	    break;
	  default:
	    printf("[31m[IO] device selection not supported: %02Xh[0m\n", _io_SPI_SEL);
	    break;
	  }
	}
	    
	return 0;
      }
    case 1:  // SPI_CTRL
      if (!write) {
	return _io_SPI_CTRL & 0x87;
      } else {
	_io_SPI_CTRL = (_io_SPI_CTRL & 0xf8) + (value & 0x07);
	return 0;
      }
    case 2:  // SPI_DATA
      if (!write) {
	switch (_io_SPI_SEL & 0x38) {
	case B68K_IO_SPI_SEL_SDA:
	  return sd_read(_io_sda);
	case B68K_IO_SPI_SEL_SDB:
	  return sd_read(_io_sdb);
	default:
	  break;
	}
      } else {
	switch (_io_SPI_SEL & 0x38) {
	case B68K_IO_SPI_SEL_SDA:
	  sd_write(_io_sda, value);
	case B68K_IO_SPI_SEL_SDB:
	  sd_write(_io_sdb, value);
	default:
	}
      }
      return 0;    
    case 4:  // UART_STS
      return _io_UART_STS;

    case 5:  // UART_DATA
      if (!write) {
	int8_t ret = _io_uart_rb[_io_uart_rb_rp];
	
	if (_io_uart_rb_rp != _io_uart_rb_wp) {
	  _io_uart_rb_rp++;
	} else {
	  printf("[IO] serial port RX underflow\n");
	  _io_UART_STS |= 1;
	}

	if (_io_uart_rb_rp == _io_uart_rb_wp) {
	  _io_IRQSTS &= ~1;

	  if ((_io_IRQSTS & _io_IRQCFG) == 0) {
	    io_irq = 0;
	  }
	}
	
	return ret;
      } else {
	_send_char(value);
	_io_UART_STS &= ~0x80;
	_io_tx_timer_ns = 86800;  // 10 bits at 115200
	return 0;
      }
      
    case 14:  // IRQCFG
      if (!write) {
	return _io_IRQCFG;
      } else {
	_io_IRQCFG = value;
	return 0;
      }

    case 15:  // IRQSTS
      if (!write) {
	return _io_IRQSTS;
      } else {
	// write nothing
	return 0;
      }

    default:
      return 0;
    }
  }

  return 0;
}


int io_init (char *sda, char *sdb)
{
  if (_serial_init(UART_DEVICE) < 0) {
    return -1;
  }

  if (sda) {
    _io_sda = sd_init("sda", sda);

    if (_io_sda == SD_HANDLE_NONE) {
      return -1;
    }
  }

  if (sdb) {
    _io_sdb = sd_init("sdb", sdb);

    if (_io_sdb == SD_HANDLE_NONE) {
      return -1;
    }
  }

  return 0;
}

void io_update_time (int t_ns)
{
  // UART TX timer
  if (_io_tx_timer_ns > 0) {
    _io_tx_timer_ns -= t_ns;
    if (_io_tx_timer_ns <= 0) {
      _io_tx_timer_ns = 0;
      _io_UART_STS |= 0x80;
    }
  }

  // something in ?
  if (! _tty_fd) return;
  
  struct pollfd pfd = {
    .fd = _tty_fd,
    .events = POLLIN,
    .revents = 0
  };

  int ret = poll(&pfd, 1, 0);

  if (ret == 0) {
    return;
  }

  if (ret < 0) {
    printf("[IO] failed to poll serial port\n");
    return;
  }

  if (pfd.revents & POLLIN) {
    uint8_t out;
    ssize_t n = read(_tty_fd, &out, 1);

    if (n == 1) {  
      if (_io_uart_rb_wp + 1 == _io_uart_rb_rp) {
	printf("[IO] serial port RX overflow\n");
	_io_UART_STS |= 2;
      } else {
	//printf("[IO] in char : %02Xh\n", out);
	_io_uart_rb[_io_uart_rb_wp++] = out;
	_io_IRQSTS |= 1;
	
	if (_io_IRQCFG & 1) {
	  io_irq = 1;
	}
      }
    } else {
      printf("[IO] failed to receive through serial port\n");
    }
  }
  
}
