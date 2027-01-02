
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sd.h"

#define TRACE_INFO(...)
//#define TRACE_INFO  printf

enum  {
  SD_DESELECT,
  SD_CMD,
  SD_CRC,
  SD_RESP_R1,
  SD_ENDED,
  SD_ERROR
} sd_state_t;

#define READ_BUFFER_LEN  512+6

struct sd_dev_t {
  uint8_t state;
  int fd;
  char *name;

  // write buffer
  uint8_t buf[6];
  int blen;
  uint32_t crc7;

  // read buffer
  uint8_t rbuf[READ_BUFFER_LEN];
  uint32_t rbwp;  // write pointer
  uint32_t rbrp;  // read pointer
};

sd_handle_t sd_init(const char *name, const char *memfile)
{
  int fd = open(memfile, O_RDWR);

  if (fd <= 0) {
    printf("[31m[SD] %s: error: cannot open file %s[0m\n", name, memfile);
    return SD_HANDLE_NONE;
  }
  
  struct sd_dev_t *psd = (struct sd_dev_t *)malloc(sizeof(struct sd_dev_t));

  if (!psd) {
    close(fd);
    printf("[31m[SD] %s: error: cannot allocate memory[0m\n", name);
    return SD_HANDLE_NONE;
  }

  psd->state = SD_DESELECT;
  psd->fd    = fd;
  psd->name  = strdup(name);
  psd->rbwp  = 0;
  psd->rbrp  = 0;

  printf("[32m[SD] %s: initialized, image is %s[0m\n", psd->name, memfile);
  return psd;
}

void sd_select(sd_handle_t handle)
{
  if (handle != SD_HANDLE_NONE) {
    struct sd_dev_t *psd = (struct sd_dev_t *)handle;

    if (psd->state == SD_DESELECT) {
      psd->state = SD_CMD;
      psd->blen  = 0;
      psd->crc7  = 0;
      psd->rbwp  = 0;
      psd->rbrp  = 0;
    }
  }
}

void sd_deselect(sd_handle_t handle)
{
  if (handle != SD_HANDLE_NONE) {
    struct sd_dev_t *psd = (struct sd_dev_t *)handle;

    psd->state = SD_DESELECT;

    if (psd->rbwp != psd->rbrp) {
      printf("[31m[SD] %s: error: some read data has not been retrieved[0m\n", psd->name);
    }
  }
}

static uint32_t _crc7 (uint32_t crc7, uint32_t bits, uint32_t count) {

  while (count--) {
    uint32_t crc;
    uint32_t b0 = (((crc7 >> 6) ^ (bits >> count)) & 1);
    
    crc =
      //     (b6 << 6) |   // di^0->6xs
      b0 |
      //      ((((_crc7_val >> 4) ^ b6) & 1) << 3) |  // di^0^4->3
      ((((crc7 >> 2) ^ b0) & 1) << 3) |  // di^0^2->3          
      //      ((_crc7_val >> 1) & 0b0110111);   // 1->0, 2->1, 3->2, 5->4, 6->5
      ((crc7 << 1) & 0b1110110);   // 0->1, 1->2, 3->4, 4->5, 5->6 

    crc7 = crc;
  }

  return crc7;
}

void sd_write(sd_handle_t handle, uint8_t byte)
{
  if (handle != SD_HANDLE_NONE) {
    struct sd_dev_t *psd = (struct sd_dev_t *)handle;
    uint32_t address = 0;

    switch (psd->state) {
    case SD_DESELECT:
      return;
    case SD_CMD:
      // ignore trailing idle bytes
      if (psd->blen == 0 && byte  == 255) break;

      psd->buf[psd->blen++] = byte;
      psd->crc7 = _crc7(psd->crc7, byte, 8);

      if (psd->blen == 5) {
	psd->state = SD_CRC;
      }
      break;
    case SD_CRC:
      if (byte != (psd->crc7 * 2 + 1)) {
	printf("[31m[SD] %s: error: bad command CRC7[0m\n", psd->name);
	psd->state = SD_ERROR;
	break;
      }

      psd->state = SD_RESP_R1;
      break;
    case SD_RESP_R1:
      if (byte != 0xff) {
	printf("[31m[SD] %s: error: expecting read cycle while in SD_RESP_R1[0m\n", psd->name);
	psd->state = SD_ERROR;
	break;
      }
	
      // CRC OK
      switch (psd->buf[0] & 0x7f) {
      case 0x40:
	// CMD0
	TRACE_INFO("[32m[SD] %s: CMD0[0m\n", psd->name);
	psd->rbuf[psd->rbwp++] = 0;  // no error
	psd->state = SD_ENDED;
	break;

      case 0x48:
	// CMD8
	TRACE_INFO("[32m[SD] %s: CMD8[0m\n", psd->name);
	psd->rbuf[psd->rbwp++] = 0;  // no error, V2
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->state = SD_ENDED;
	break;

      case 0x51:
	// CMD17
	address = psd->buf[1];
	address = (address << 8) + psd->buf[2];
	address = (address << 8) + psd->buf[3];
	address = (address << 8) + psd->buf[4];

	address *= 512;  // TODO: not to do for SDHC
	
	TRACE_INFO("[32m[SD] %s: CMD17 (%08Xh)[0m\n", psd->name, address);
	psd->rbuf[psd->rbwp++] = 0;     // no error
	psd->rbuf[psd->rbwp++] = 0xff;  // some delay
	psd->rbuf[psd->rbwp++] = 0xff;  // some delay
	psd->rbuf[psd->rbwp++] = 0xff;  // some delay
	psd->rbuf[psd->rbwp++] = 0;     // ready, data next

	if (lseek(psd->fd, address, SEEK_SET) < 0) {
	  printf("[31m[SD] %s: error: SD file seek failed at address %Xh[0m\n", psd->name, address);
	  memset(psd->rbuf + psd->rbwp, 0, 512);
	} else {
	  if (read(psd->fd, psd->rbuf + psd->rbwp, 512) != 512) {
	    printf("[31m[SD] %s: error: SD file read failed at address %Xh[0m\n", psd->name, address);
	    memset(psd->rbuf + psd->rbwp, 0, 512);
	  }
	}
	psd->rbwp += 512;
	psd->state = SD_ENDED;
	break;
	
      case 0x7A:
	// CMD58
	TRACE_INFO("[32m[SD] %s: CMD58[0m\n", psd->name);
	psd->rbuf[psd->rbwp++] = 0;  // no error
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->rbuf[psd->rbwp++] = 0;
	psd->state = SD_ENDED;
	break;
	
      case 0x77:
	// CMD55
	TRACE_INFO("[32m[SD] %s: CMD55[0m\n", psd->name);
	psd->rbuf[psd->rbwp++] = 0;  // no error
	psd->state = SD_ENDED;
	break;
	
      case 0x69:
	// CMD41
	TRACE_INFO("[32m[SD] %s: CMD41[0m\n", psd->name);
	psd->rbuf[psd->rbwp++] = 0;  // no error
	psd->state = SD_ENDED;
	break;
	
      default:
	printf("[31m[SD] %s: error: bad command %02Xh[0m\n", psd->name, psd->buf[0] & 0x7f);
	psd->state = SD_ERROR;
	break;
      }

      break;
    case SD_ERROR:
      break;
    case SD_ENDED:
      break;
    }
  }
}

uint8_t sd_read(sd_handle_t handle)
{
  if (handle != SD_HANDLE_NONE) {
    struct sd_dev_t *psd = (struct sd_dev_t *)handle;

    if (psd->rbrp != psd->rbwp) {
      return psd->rbuf[psd->rbrp++];
    } else {
      printf("[31m[SD] %s: error: read buffer overflow[0m\n", psd->name);
    }
  }

  return 0;
}


