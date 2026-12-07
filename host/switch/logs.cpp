#include "../core/include/hostlogs.h"

extern "C" {

int HostLogOpen(const char *) {
    return -1;
}

void HostLogStart(void) {
}

void HostReportsStart(int) {
}

int HostSendReport(void) {
    return -1;
}

int HostReportSelfTest(void) {
    return -1;
}
}
