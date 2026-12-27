// La Corbeille de macOS : NSFileManager (Objective-C, d'où ce fichier .mm).
// [C++] Un fichier .mm est de l'« Objective-C++ » : du C++ dans lequel on
// peut aussi appeler les classes d'Apple ([objet message:paramètre]).
// Même interface que la version Windows (Trash.cpp).

#include "../Trash.hpp"
#include "../Utf8.hpp"

#import <Foundation/Foundation.h>

bool moveToTrash(const std::vector<std::filesystem::path>& files, std::string& error)
{
    // @autoreleasepool : les objets temporaires d'Objective-C sont libérés à la sortie.
    @autoreleasepool {
        NSFileManager* manager = [NSFileManager defaultManager];
        for (const std::filesystem::path& file : files) {
            NSString* path = [NSString stringWithUTF8String:toUtf8(file).c_str()];
            NSError* failure = nil;
            if (![manager trashItemAtURL:[NSURL fileURLWithPath:path] resultingItemURL:nil error:&failure]) {
                error = failure ? [[failure localizedDescription] UTF8String] : "Corbeille indisponible";
                return false;
            }
        }
    }
    return true;
}
