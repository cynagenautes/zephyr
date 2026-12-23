/* Audit scratch test: OT core parsing of an Imm-Ack with/without FCS bytes counted in mLength. */
#include <stdio.h>
#include <string.h>
#include "mac/mac_frame.hpp"
using namespace ot;
static void ParseAck(uint8_t aLength)
{
    uint8_t      psdu[OT_RADIO_FRAME_MAX_SIZE];
    otRadioFrame raw;
    memset(psdu, 0, sizeof(psdu));
    memset(&raw, 0, sizeof(raw));
    psdu[0] = 0x02; psdu[1] = 0x00; psdu[2] = 0x5a;
    raw.mPsdu = psdu; raw.mLength = aLength;
    Mac::RxFrame &frame = *static_cast<Mac::RxFrame *>(&raw);
    Mac::RxFrame::ParseInfo info;
    Error error = info.ParseFrom(frame, Mac::Frame::kParseFully);
    printf("ACK mLength=%u -> ParseFrom error=%d, mParsedFully=%d, mParsedAddrFields=%d, mIsFramePending=%d\n",
           aLength, static_cast<int>(error), info.mParsedFully, info.mParsedAddrFields, info.mIsFramePending);
}
int main(void) { ParseAck(3); ParseAck(5); printf("kErrorParse=%d kErrorNone=%d\n", (int)kErrorParse, (int)kErrorNone); return 0; }
