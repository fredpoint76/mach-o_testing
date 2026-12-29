// Default settings that image.sh adds to Camino, for old and new home directories.
// There is no network, but there is a site in the virtual machine: do not go offline.
pref("network.manage-offline-status", false);
// Closing the window stops the machine at once: write the history every 10 seconds,
// not every 2 minutes.
pref("places.syncDBTableIntervalInSecs", 10);
