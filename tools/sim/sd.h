
#ifndef _sd_h_
#define _sd_h_

typedef void *sd_handle_t;

#define SD_HANDLE_NONE  0

extern sd_handle_t sd_init(const char *name, const char *memfile);
extern void sd_select(sd_handle_t handle);
extern void sd_deselect(sd_handle_t handle);
extern void sd_write(sd_handle_t handle, uint8_t byte);
extern uint8_t sd_read(sd_handle_t handle);

#endif // _sd_h_
