// hosts may or may not send Content-Encoding: gzip, so the body is gunzipped only when it still is gzip
export async function maybeGunzip(bytes: Uint8Array): Promise<Uint8Array>
{
    if (bytes.length < 2 || bytes[0] !== 0x1f || bytes[1] !== 0x8b) return bytes;
    const body = new Blob([bytes as BlobPart]).stream().pipeThrough(new DecompressionStream("gzip"));
    return new Uint8Array(await new Response(body).arrayBuffer());
}
