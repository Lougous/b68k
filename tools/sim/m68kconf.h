#ifndef M68KCONF__HEADER
#define M68KCONF__HEADER

#define M68K_OPT_OFF             0
#define M68K_OPT_ON              1
#define M68K_OPT_SPECIFY_HANDLER 2

#define M68K_COMPILE_FOR_MAME    M68K_OPT_OFF

/* Plain Motorola 68000 only */
#define M68K_EMULATE_010         M68K_OPT_OFF
#define M68K_EMULATE_EC020       M68K_OPT_OFF
#define M68K_EMULATE_020         M68K_OPT_OFF
#define M68K_EMULATE_030         M68K_OPT_OFF
#define M68K_EMULATE_040         M68K_OPT_OFF

/* Route all reads through m68k_read_memory_8/16/32() */
#define M68K_SEPARATE_READS      M68K_OPT_OFF
#define M68K_SIMULATE_PD_WRITES  M68K_OPT_OFF

/* Simple instruction-level defaults (no prefetch queue or trace overhead) */
#define M68K_EMULATE_INT_ACK     M68K_OPT_OFF
#define M68K_EMULATE_BKPT_ACK    M68K_OPT_OFF
#define M68K_EMULATE_TRACE       M68K_OPT_OFF
#define M68K_EMULATE_RESET       M68K_OPT_OFF
#define M68K_EMULATE_PREFETCH    M68K_OPT_OFF
#define M68K_EMULATE_ADDRESS_ERROR M68K_OPT_OFF
#define M68K_INSTRUCTION_HOOK    M68K_OPT_OFF
#define M68K_LOG_ENABLE          M68K_OPT_OFF
#define M68K_LOG_1010_1111       M68K_OPT_OFF

/* Forward FC2..FC0 before every memory access */
#define M68K_EMULATE_FC          M68K_OPT_SPECIFY_HANDLER
void my_m68k_set_fc(unsigned int new_fc);
#define M68K_SET_FC_CALLBACK(A)  my_m68k_set_fc(A)

/* 64-bit integer support and inline specifier */
#define M68K_USE_64_BIT          M68K_OPT_ON
#define INLINE                   static inline

#endif /* M68KCONF__HEADER */
