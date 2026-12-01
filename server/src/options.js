// Validation for the reply tool's answer options.
export const OPTIONS_ERROR = 'options must be 2 to 6 strings of 1 to 80 characters';

export function checkOptions(options) {
  if (options === undefined) return null;
  const ok = Array.isArray(options)
    && options.length >= 2 && options.length <= 6
    && options.every((o) => typeof o === 'string' && o.length >= 1 && o.length <= 80);
  return ok ? null : OPTIONS_ERROR;
}
