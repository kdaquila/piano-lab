// Writing settings.toml: every setting with its description and range, set when it differs from
// the built-in value and otherwise commented out, so uncommenting one sets it.

import { highestKey, lowestKey, type SettingInfo, type SettingValue } from '@piano-lab/web-api';
import { sameValue, tomlValue } from './format.ts';
import { choicesText, numberText, unitSuffix } from './reading.ts';
import { builtInValues, splitName, type SettingsSchema } from './schema.ts';

/** The settings file's opening comment. */
const introduction = `# piano-lab settings
#
# Only what you change needs to be here. A setting that is commented out uses the built-in value
# shown: remove the # in front of it to change it. Problems in this file are reported (in the
# log, and by 'piano-lab render'), and the built-in value is used instead.
#
# piano-lab rewrites this file when settings change in the app, so edit it while piano-lab is
# stopped. Your own comments and anything piano-lab doesn't know aren't kept, but whenever the
# file holds something piano-lab didn't write, it first copies it to settings.toml.bak.
`;

/** The comment describing a setting: what it is, and its range or choices. */
function aboutLine(info: SettingInfo): string {
    if (info.choices !== undefined) {
        return `# ${info.description} (${choicesText(info.choices)})\n`;
    }
    if (info.kind !== 'number' && info.kind !== 'curve') {
        return `# ${info.description}\n`;
    }
    const min = numberText(info, info.min ?? -Infinity);
    const max = numberText(info, info.max ?? Infinity);
    if (info.kind === 'curve') {
        return `# ${info.description} (${min}-${max}${unitSuffix(info)}; [key, value] points, keys ${String(lowestKey)}-${String(highestKey)})\n`;
    }
    return `# ${info.description} (${min}-${max}${unitSuffix(info)})\n`;
}

/**
 * The settings file for `values` (settings by name; any left out are the built-in value): every
 * setting in `schema` with its description and valid range. Those that differ from the built-in
 * value are set; the rest are commented out, showing the built-in value.
 */
export function settingsText(
    values: ReadonlyMap<string, SettingValue>,
    schema: SettingsSchema,
): string {
    let text = introduction;
    for (const section of schema.sections) {
        text += `\n# ${section.about}\n[${section.name}]\n`;
        for (const info of schema.settings) {
            const { section: owner, key } = splitName(info.name);
            if (owner !== section.name) {
                continue;
            }
            const value = values.get(info.name) ?? info.defaultValue;
            const changed = !sameValue(value, info.defaultValue);
            text += `\n${aboutLine(info)}${changed ? '' : '# '}${key} = ${tomlValue(value)}\n`;
        }
    }
    return text;
}

/** The starter settings file: every setting commented out, showing its built-in value. */
export function starterSettings(schema: SettingsSchema): string {
    return settingsText(builtInValues(schema), schema);
}
