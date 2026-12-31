#include <stdint.h>
#include <stdio.h>

extern uint8_t _memory[];

uint8_t READ8(uint32_t addr)
{
  return _memory[addr];
}
  
uint16_t READ16(uint32_t addr)
{
  uint16_t w = _memory[addr];
  
  return (w << 8) + _memory[addr+1];
}
  
uint32_t READ32(uint32_t addr)
{
  uint32_t l = _memory[addr];
  l = (l << 8) + _memory[addr+1];
  l = (l << 8) + _memory[addr+2];
  l = (l << 8) + _memory[addr+3];
  
  return l;
}
  

void md (int wsize, uint32_t base, int len)
{
  static unsigned char cbuf[16]; 
  int i, c;
  
  if (wsize == 1) {
    uint32_t a;
    a = base;

    /* align */
    int start = a & 15;
    int lstart = start;

    for (i = start; i < (len+start); i++, a++) {
      cbuf[i & 15] = READ8(a);

      if (((i & 15) == 15) || (i == (len+start-1))) {
	/* end of line */
	printf("%08x   ", (unsigned int)a & 0xfffffff0);

	for (c = 0; c < 16; c++) {
	  if ((c < lstart) || (c > (i & 15))) {
	    printf("   ");
	  } else {
	    printf("%02x ", cbuf[c]);
	  }
	}

	printf("   ");
      
	for (c = 0; c < 16; c++) {
	  if ((c < lstart) || (c > (i & 15))) {
	    printf(" ");
	  } else {
	    if (cbuf[c] >= 32) {
	      printf("%c", cbuf[c]);
	    } else {
	      printf(".");
	    }
	  }
	}

	putchar('\n');
	lstart = 0;
      }
    }
  } else if (wsize == 2) {
    uint32_t a = base;

    /* align */
    int start = a & 15;
    int lstart = start;

    for (i = start; i < (len+start); i += 2) {

      if (((i & 15) == 14) || (i == (len+start-2))) {
	/* end of line */
	printf("%08x   ", a & 0xfffffff0);

	for (c = 0; c < 16; c += 2) {
	  if ((c < lstart) || (c > (i & 14))) {
	    printf("     ");
	  } else {
	    printf("%04x ", READ16(a));
	    a += 2;
	  }

	}

	putchar('\n');
	lstart = 0;
      }
    }
  } else {
    // 32-bits
    uint32_t a = base;

    /* align */
    int start = a & 15;
    int lstart = start;

    for (i = start; i < (len+start); i += 4) {

      if (((i & 15) == 12) || (i == (len+start-4))) {
	/* end of line */
	printf("%08x   ", a & 0xfffffff0);

	for (c = 0; c < 16; c += 4) {
	  if ((c < lstart) || (c > (i & 12))) {
	    printf("         ");
	  } else {
	    printf("%08x ", READ32(a));
	    a += 4;
	  }

	}

	putchar('\n');
	lstart = 0;
      }
    }
  }
  
  return;
}

