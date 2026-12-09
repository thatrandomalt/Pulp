// Pulp's built-in host (launcher/host.c) on its own, for the server tests: PORT and PULP_PASSWORD from the
// environment (ASCII), the leader's host controls on. Runs until killed. From server/:
//   node test/identity_test.js ../client/dev/harness/t_host.exe
#include "../../launcher/host.c"

int main(void) {
    char port[16] = "8080", pw[256] = "", err[200];
    GetEnvironmentVariableA("PORT", port, sizeof(port));
    GetEnvironmentVariableA("PULP_PASSWORD", pw, sizeof(pw));
    host_leader_controls(1);
    if (!host_start(atoi(port), pw, NULL, err, sizeof(err))) { printf("%s\n", err); return 1; }
    Sleep(INFINITE);
    return 0;
}
