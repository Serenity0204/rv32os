export function formatCount(n: number): string
{
    if (n >= 1e9) return `${(n / 1e9).toFixed(2)}G`;
    if (n >= 1e6) return `${(n / 1e6).toFixed(2)}M`;
    if (n >= 1e3) return `${(n / 1e3).toFixed(1)}K`;
    return String(Math.round(n));
}

export function formatBytes(n: number): string
{
    return n >= 1024 * 1024 ? `${(n / 1024 / 1024).toFixed(1)} MB` : `${Math.round(n / 1024)} KB`;
}

export function formatSeconds(ms: number): string
{
    return `${(ms / 1000).toFixed(2)}s`;
}

export function formatExact(n: number, unit?: "%"): string
{
    return unit === "%" ? `${n}%` : n.toLocaleString("en-US");
}

// 10.46M, 1,234; the exact value belongs in a tooltip
export function formatMetric(n: number, unit?: "%"): string
{
    if (unit === "%") return `${n}%`;
    if (n >= 1e9) return `${(n / 1e9).toFixed(2)}G`;
    if (n >= 1e6) return `${(n / 1e6).toFixed(2)}M`;
    return formatExact(n);
}
