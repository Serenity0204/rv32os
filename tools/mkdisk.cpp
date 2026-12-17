#include "DiskImage.hpp"
#include <iostream>
#include <string>

// build time tool: packs files into a fresh disk image, each stored under the path given
// usage: mkdisk <out.img> <file|name=file>...   (name=file stores the file under another name)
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
        std::string arg = argv[i];
        size_t eq = arg.find('=');
        std::string name = eq == std::string::npos ? arg : arg.substr(0, eq);
        std::string path = eq == std::string::npos ? arg : arg.substr(eq + 1);
        if (!image.addHostFile(name, path))
        {
            std::cerr << "mkdisk: cannot add " << path << "\n";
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
