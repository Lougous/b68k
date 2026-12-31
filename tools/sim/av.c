#include <stdint.h>
#include <stdio.h>

extern void unexpected_access(char *info);

uint8_t _av_cfgnsts;
uint8_t _av_vram[512*1024];

uint8_t _av_flex_bank = 0;
uint8_t _av_flex_irq_enable = 0;

uint8_t av_access (uint32_t address, uint8_t write, uint8_t value)
{
  address &= 0x1FFFF;  // mapping 128kiB
  
  if (address < 0x80) {
    // AVMGR
    if (write) {
      _av_cfgnsts = value & 0xC0;
      return 0;
    } else {
      if (_av_cfgnsts & 0x60) {
	return _av_cfgnsts + 3;
      } else {
	return _av_cfgnsts;
      }
    }
  } else if (address < 0x100) {
    // flex
    if (write) {
      switch (address & 7) {
      case 0:
	_av_flex_irq_enable = value & 1;
	return 0;
      case 1:
	_av_flex_bank = (value >> 4) & 7;
	return 0;
      case 4:
	// gpu0
	// TODO
	return 0;
      case 5:
	// gpu1
	// TODO
	return 0;
      default:
	unexpected_access("AV flex spare register");
	return 0;
      }
    } else {
      // read
      // TODO GPU busy
      // TODO interrupt
      return (_av_flex_bank << 4) + _av_flex_irq_enable;
    }
  } else if (address < 0x180) {
    // RAMDAC
    return 0;
  } else if (address < 0x200) {
    // OPL2
    if (write) {
      printf("[OPL2] write address %X\n", address);
    }
    return 0;
  } else if (address < 0x8000) {
    // mirror
    unexpected_access("AV mirrored registers");
    return 0;
  } else if (address < 0x10000) {
    // VRAM
    if (write) {
      _av_vram[(((uint32_t)_av_flex_bank) << 15) + address] = value;
    } else {
      unexpected_access("AV VRAM read");
      return 0;
    }
  } else if (address < 0x20000) {
    // VRAM
    if (write) {
      _av_vram[(((uint32_t)_av_flex_bank) << 15) + (address - 0x10000)] = value;
    } else {
      unexpected_access("AV VRAM read");
      return 0;
    }
  } else {
    unexpected_access("AV IMPOSSIBLE");
    return 0;
  }

  return 0;
}
	  
