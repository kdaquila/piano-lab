// A name for this device, guessed from its browser (e.g. "Chrome on Android"), for the pairing
// screen to offer. People change it there; it only labels the device in the laptop's list.

/** The browser, by the marks browsers put in their user agent, most specific first. */
const browsers: readonly [RegExp, string][] = [
    [/\bEdg(?:e|A|iOS)?\//, 'Edge'],
    [/\bSamsungBrowser\//, 'Samsung Internet'],
    [/\bOPR\//, 'Opera'],
    [/\b(?:Firefox|FxiOS)\//, 'Firefox'],
    [/\b(?:Chrome|CriOS)\//, 'Chrome'],
    [/\bSafari\//, 'Safari'],
];

/** The system, likewise. */
const systems: readonly [RegExp, string][] = [
    [/\biPad\b/, 'iPad'],
    [/\biP(?:hone|od)\b/, 'iPhone'],
    [/\bAndroid\b/, 'Android'],
    [/\bCrOS\b/, 'ChromeOS'],
    [/\bWindows\b/, 'Windows'],
    [/\bMac(?:intosh| OS X)\b/, 'Mac'],
    [/\bLinux\b/, 'Linux'],
];

/** The first name in `list` whose mark is in `userAgent`. */
function find(list: readonly [RegExp, string][], userAgent: string): string | undefined {
    return list.find(([mark]) => mark.test(userAgent))?.[1];
}

/** A name for the device whose browser sends `userAgent`. */
export function guessDeviceName(userAgent: string): string {
    const browser = find(browsers, userAgent);
    const system = find(systems, userAgent);
    if (browser !== undefined && system !== undefined) return `${browser} on ${system}`;
    return browser ?? (system === undefined ? 'A device' : `A browser on ${system}`);
}
