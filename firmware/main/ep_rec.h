#pragma once
/* Records every sensor and GPS message to /sdcard/EPTS/Sxxxxx.EPT (format: ep_logfmt.h). */
#include <stdbool.h>
#include "esp_err.h"

typedef enum { EP_REC_OFF, EP_REC_RUNNING, EP_REC_FAILED } ep_rec_state_t;

esp_err_t ep_rec_start(void);
void ep_rec_stop(void);               /* finishes and closes the file; safe to call at any time */
ep_rec_state_t ep_rec_state(void);    /* FAILED = the card stopped accepting data */
bool ep_rec_has_fix(void);            /* GPS has been good (ep_pvt_good) for 10 s, up to now */
void ep_rec_status(float vsys);       /* adds a status record */
