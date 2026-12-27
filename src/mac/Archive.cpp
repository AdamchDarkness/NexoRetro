// Archive sous macOS : comme sous Windows, on confie les .zip à tar.
// Celui de macOS (/usr/bin/tar, « bsdtar ») est le même programme que le
// tar.exe de Windows : mêmes options, il lit et écrit les .zip (et lit les .7z).
// Même interface que la version Windows (Archive.cpp).

#include "../Archive.hpp"
#include "../Utf8.hpp"

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>

extern char** environ; // [C] les variables d'environnement du programme

namespace fs = std::filesystem;

namespace {

// Lance /usr/bin/tar avec ces arguments et attend qu'il ait fini.
// output : si non nul, reçoit ce que tar écrit (sa sortie standard).
// Renvoie le code de sortie de tar (0 = réussi), -1 s'il n'a pas démarré.
int runTar(const std::vector<std::string>& args, std::string* output)
{
    // [C] posix_spawn veut un tableau de char* terminé par nullptr.
    std::vector<std::string> all{"tar"};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& a : all)
        argv.push_back(a.data());
    argv.push_back(nullptr);

    // Un « tuyau » (pipe) : ce que tar écrit d'un côté, on le lit de l'autre.
    int pipeFds[2] = {-1, -1};
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (output && pipe(pipeFds) == 0) {
        posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDOUT_FILENO);
        posix_spawn_file_actions_addclose(&actions, pipeFds[0]);
    } else {
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    }
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    pid_t pid = 0;
    const int started = posix_spawn(&pid, "/usr/bin/tar", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (pipeFds[1] >= 0)
        close(pipeFds[1]); // (sinon la lecture ne verrait jamais la fin)
    if (started == 0 && output && pipeFds[0] >= 0) {
        char buffer[4096];
        ssize_t n = 0;
        while ((n = read(pipeFds[0], buffer, sizeof(buffer))) > 0)
            output->append(buffer, static_cast<size_t>(n));
    }
    if (pipeFds[0] >= 0)
        close(pipeFds[0]);
    if (started != 0)
        return -1;
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status))
        return -1;
    return WEXITSTATUS(status);
}

} // namespace

namespace archive {

bool extract(const fs::path& file, const fs::path& dest)
{
    std::error_code ec;
    fs::create_directories(dest, ec);
    return runTar({"-xf", toUtf8(file), "-C", toUtf8(dest)}, nullptr) == 0;
}

bool zipFolder(const fs::path& folder, const fs::path& file)
{
    std::error_code ec;
    fs::remove(file, ec); // tar ne remplace pas une archive existante
    // -a : le format vient de l'extension (.zip) ; -C : on se place dans le
    // dossier, et "." prend tout son contenu.
    return runTar({"-a", "-cf", toUtf8(file), "-C", toUtf8(folder), "."}, nullptr) == 0 && fs::exists(file, ec);
}

std::vector<fs::path> list(const fs::path& file)
{
    // "tar -tf" : une ligne par élément ; les dossiers finissent par "/".
    std::string output;
    std::vector<fs::path> files;
    if (runTar({"-tf", toUtf8(file)}, &output) != 0)
        return files;
    size_t start = 0;
    while (start < output.size()) {
        size_t end = output.find('\n', start);
        if (end == std::string::npos)
            end = output.size();
        std::string name = output.substr(start, end - start);
        if (!name.empty() && name.back() != '/')
            files.push_back(fromUtf8(name));
        start = end + 1;
    }
    return files;
}

} // namespace archive
