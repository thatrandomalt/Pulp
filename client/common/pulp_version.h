// Pulp version = date of the GitHub release it belongs to (YY.MM.DD), plus ".N" for a second release that day.
// Bumped by hand in its own commit. Peers only compare it as a whole string; the updater (launcher/update.h)
// compares the release tag (v + this) field by field.
#define PULP_VER_Y 26
#define PULP_VER_M 12
#define PULP_VER_D 22
#define PULP_VER_N 2               // that day's release number (fourth field of the file version)
#define PULP_VERSION   "26.12.22.2"
#define PULP_VERSION_W L"26.12.22.2"
