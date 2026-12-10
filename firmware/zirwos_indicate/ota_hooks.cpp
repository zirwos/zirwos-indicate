// Arduino marks a freshly installed image as good by itself unless this returns true.
// We decide in otaLoop() (ota.ino), after the new firmware has reached the relay.
extern "C" bool verifyRollbackLater() { return true; }
