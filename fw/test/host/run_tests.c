#include <stdio.h>

int g_checks;
int g_failures;

void test_sensirion(void);
void test_sps30(void);
void test_bthome(void);
void test_readings(void);
void test_schedule(void);
void test_climate(void);
void test_thermal(void);
void test_dps368(void);
void test_tmp117(void);
void test_calibration(void);
void test_bthome_extra(void);
void test_command(void);
#ifdef WITH_UI
void test_ui(void);
#endif

#define RUN(fn)                                   \
    do {                                          \
        int before = g_failures;                  \
        fn();                                     \
        printf("%-16s %s\n", #fn, g_failures == before ? "ok" : "FAILED"); \
    } while (0)

int main(void)
{
    RUN(test_sensirion);
    RUN(test_sps30);
    RUN(test_bthome);
    RUN(test_readings);
    RUN(test_schedule);
    RUN(test_climate);
    RUN(test_thermal);
    RUN(test_dps368);
    RUN(test_tmp117);
    RUN(test_calibration);
    RUN(test_bthome_extra);
    RUN(test_command);
#ifdef WITH_UI
    RUN(test_ui);
#endif
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
