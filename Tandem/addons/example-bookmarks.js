// Example, off by default: Tools > Addons turns it on. Adds a button per folder.
const folders = { Downloads: '%USERPROFILE%\\Downloads', Documents: '%USERPROFILE%\\Documents', GitHub: '%USERPROFILE%\\Documents\\GitHub' };
Object.keys(folders).forEach(name => app.button({ label: name, icon: '\uE8D5', tip: folders[name], run: () => app.pane.go(folders[name]) }));
