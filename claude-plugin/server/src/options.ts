// Validation for the reply tool's answer options.
export const OPTIONS_ERROR = 'options must be 2 to 6 non-blank strings of 1 to 80 characters';

export function checkOptions(options: unknown): string | null {
  if (options === undefined) return null;
  // Non-blank: an option of only white space would send a blank message when clicked.
  const ok =
    Array.isArray(options) &&
    options.length >= 2 &&
    options.length <= 6 &&
    options.every((o: unknown) => typeof o === 'string' && o.trim().length >= 1 && o.length <= 80);
  return ok ? null : OPTIONS_ERROR;
}
