export interface Program
{
    name: string;
    path: string;
    size: number;
    description: string;
    interactive: boolean;
    spawns: string[];
}

export async function loadPrograms(assetBase: string): Promise<Program[]>
{
    const response = await fetch(new URL("programs.json", assetBase));
    if (!response.ok) throw new Error(`programs.json: HTTP ${response.status}`);
    return response.json();
}
