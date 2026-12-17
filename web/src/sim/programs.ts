export interface Program
{
    name: string;
    path: string;
    size: number;
    description: string;
    interactive: boolean;
    spawns: string[];
    // guest RAM in MB when the program needs more than the default
    ram?: number;
}

export async function loadPrograms(assetBase: string): Promise<Program[]>
{
    const response = await fetch(new URL("programs.json", assetBase));
    if (!response.ok) throw new Error(`programs.json: HTTP ${response.status}`);
    return response.json();
}
