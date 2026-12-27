// The virtual machine has no network: open the site that it holds, instead of the
// welcome page for a new version, and do not look for lists of dangerous sites.
user_pref("browser.startup.homepage", "http://serveur.essai/");
user_pref("browser.startup_page_override.version", "2.1.2");
user_pref("browser.safebrowsing.enabled", false);
user_pref("browser.safebrowsing.malware.enabled", false);
user_pref("camino.check_default_browser", false);
// Camino starts its programs for news feeds once, so that Mac OS X knows them. Here,
// launchd refuses: that needs the session of a user.
user_pref("camino.last_feed_prelaunch_version", "2112.03.08");
