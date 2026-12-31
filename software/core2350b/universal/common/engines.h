#pragma once
#include "neos.h"
#include "sms.h"
#include "v9968.h"
extern Sms sms;
extern v9968_t hra;
extern volatile Engine engine;
extern volatile unsigned request;
extern volatile uint32_t sms_epoch;
enum { SELECT_NEW = 1, SELECT_OLD, RETURN_SUPER };
