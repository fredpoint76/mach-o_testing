// The virtual machine has no network: open the site that it holds, instead of the
// welcome page for a new version, and do not look for lists of dangerous sites.
user_pref("browser.startup.homepage", "http://serveur.essai/");
user_pref("browser.startup_page_override.version", "2.1.2");
user_pref("browser.safebrowsing.enabled", false);
user_pref("browser.safebrowsing.malware.enabled", false);
user_pref("camino.check_default_browser", false);
// Camino starts its programs for news feeds once, so that Mac OS X knows them. They
// only send the feed to web sites. Here, ../flux shows it.
user_pref("camino.last_feed_prelaunch_version", "2112.03.08");
