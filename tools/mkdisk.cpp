#include "DiskImage.hpp"
#include <iostream>

// build time tool: packs files into a fresh disk image, each stored under the path given
// usage: mkdisk <out.img> <file>...
int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: mkdisk <out.img> <file>...\n";
        return 1;
    }

    DiskImage image;
    for (int i = 2; i < argc; ++i)
    {
        if (!image.addHostFile(argv[i], argv[i]))
        {
            std::cerr << "mkdisk: cannot add " << argv[i] << "\n";
            return 1;
        }
    }

    if (!image.save(argv[1]))
    {
        std::cerr << "mkdisk: cannot write " << argv[1] << "\n";
        return 1;
    }
    return 0;
}
