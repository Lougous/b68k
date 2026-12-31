#include <stdint.h>
#include <stdio.h>
#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <poll.h>

#define UART_DEVICE  "/tmp/ttyV1"

uint8_t io_irq = 0;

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
uint8_t _io_reg      = 0;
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


int io_init ()
{
  if (_serial_init(UART_DEVICE) < 0) {
    return -1;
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
