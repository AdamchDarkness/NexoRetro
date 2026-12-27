cmake_minimum_required(VERSION 3.24)
project(NexoRetro VERSION 0.12.0 LANGUAGES C CXX)

# macOS : un peu d'Objective-C (SDL) et d'Objective-C++ (src/mac/Trash.mm),
# les langages des bibliothèques d'Apple. À déclarer ici, avant tout le reste.
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Le "runtime" C/C++ de Microsoft (vcruntime140.dll...) est inclus DANS
# l'exécutable : il marche sur un PC qui n'a pas installé le "Visual C++
# Redistributable" (celui d'un ami, par exemple). Valable aussi pour SDL et
# les autres bibliothèques compilées ici (déclaré avant elles).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Certaines bibliothèques (Opus) déclarent une très vieille version minimale de
# CMake, qui ignore la ligne ci-dessus : elles seraient compilées avec le
# runtime en DLL (/MD), d'où des conflits à l'édition de liens. La politique
# CMP0091 « NEW » leur impose aussi notre choix.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

# --- SDL3 : fenêtre, rendu, son et manettes --------------------------------
# Téléchargé et compilé automatiquement au premier "cmake", puis lié en
# statique : l'exécutable final n'a besoin d'aucune DLL à côté de lui.
include(FetchContent)
if(ANDROID)
    # Android : SDL est une bibliothèque partagée (libSDL3.so), chargée par
    # le code Java de SDL (SDLActivity) avant la nôtre (libmain.so).
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    SDL3
    # Archive officielle de la release (elle contient VERSION.txt : sans lui,
    # SDL interroge git et se trompe de dépôt).
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.28/SDL3-3.2.28.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(SDL3)

# OpenGL : fourni par le système (opengl32.lib sous Windows). Android n'a
# qu'OpenGL ES 3 (libGLESv3.so), la version « téléphone » d'OpenGL.
if(ANDROID)
    add_library(nexo_gl INTERFACE)
    target_link_libraries(nexo_gl INTERFACE GLESv3 EGL)
    set(NEXO_SDL SDL3::SDL3-shared)
else()
    find_package(OpenGL REQUIRED)
    add_library(nexo_gl INTERFACE)
    target_link_libraries(nexo_gl INTERFACE OpenGL::GL)
    set(NEXO_SDL SDL3::SDL3-static)
endif()

# --- Vulkan : seulement les en-têtes officiels (Khronos) --------------------
# Pas de bibliothèque à lier : vulkan-1.dll, installée avec le pilote de la
# carte graphique, est chargée à l'exécution (voir src/VulkanRender.cpp).
# Sans elle, les cores Vulkan ne marchent pas, mais tout le reste si.
set(VULKAN_HEADERS_ENABLE_MODULE OFF CACHE BOOL "" FORCE) # pas de module C++20 : les en-têtes suffisent
FetchContent_Declare(
    vulkan_headers
    URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.3.290.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(vulkan_headers)

# --- Dear ImGui : l'interface graphique -------------------------------------
# ImGui n'a pas de CMakeLists.txt : on compile nous-mêmes ses fichiers, avec
# les "backends" qui le branchent sur SDL3 (entrées) et OpenGL 3 (dessin).
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.9b.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC ${NEXO_SDL} nexo_gl)
if(ANDROID)
    # Mode ES 2 : marche aussi dans un contexte ES 3, et c'est le seul possible
    # sur les GPU limités à OpenGL ES 2.0 (Mali-450 des boîtiers TV).
    target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES2)
endif()

# --- miniupnpc : demander à la box d'ouvrir un port (UPnP) ------------------
set(UPNPC_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(UPNPC_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(UPNPC_BUILD_SAMPLE OFF CACHE BOOL "" FORCE)
set(UPNPC_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    miniupnpc
    URL https://github.com/miniupnp/miniupnp/archive/refs/tags/miniupnpc_2_3_3.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR miniupnpc
)
FetchContent_MakeAvailable(miniupnpc)

# --- QR Code generator (Nayuki, licence MIT) : le code d'invitation en QR ----
# Un téléphone le scanne pour rejoindre le salon sans rien taper.
FetchContent_Declare(
    qrcodegen
    URL https://github.com/nayuki/QR-Code-generator/archive/refs/tags/v1.8.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(qrcodegen) # (pas de CMakeLists.txt : simple téléchargement)
add_library(qrcodegen STATIC ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp)
target_include_directories(qrcodegen PUBLIC ${qrcodegen_SOURCE_DIR}/cpp)

# --- Opus : la compression de la voix (chat vocal) --------------------------
# Le codec libre de référence pour la voix sur Internet (Discord, WebRTC) :
# 20 ms de voix tiennent dans environ 60 octets.
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
# Opus choisit lui-même son runtime C : on lui demande le même que le nôtre
# (statique, /MT), sinon conflits à l'édition de liens (LNK4098, LNK4217).
set(OPUS_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    opus
    URL https://github.com/xiph/opus/releases/download/v1.5.2/opus-1.5.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(opus)

# --- rcheevos : les succès RetroAchievements ---------------------------------
# La bibliothèque officielle de RetroAchievements : elle lit la mémoire du jeu
# à chaque image et reconnaît les exploits ("battre le premier boss sans être
# touché"). Elle ne fait aucun accès réseau elle-même : c'est nous qui
# transportons ses requêtes (voir src/Achievements.cpp). Pas de CMake fourni :
# on compile ses fichiers .c nous-mêmes.
FetchContent_Declare(
    rcheevos
    URL https://github.com/RetroAchievements/rcheevos/archive/refs/tags/v12.5.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(rcheevos)
file(GLOB RCHEEVOS_SOURCES
    ${rcheevos_SOURCE_DIR}/src/*.c
    ${rcheevos_SOURCE_DIR}/src/rapi/*.c
    ${rcheevos_SOURCE_DIR}/src/rcheevos/*.c
    ${rcheevos_SOURCE_DIR}/src/rhash/*.c)
add_library(rcheevos STATIC ${RCHEEVOS_SOURCES})
target_include_directories(rcheevos PUBLIC ${rcheevos_SOURCE_DIR}/include ${rcheevos_SOURCE_DIR}/src
                           PRIVATE third_party/libretro)
# RC_CLIENT_SUPPORTS_HASH : rc_client calcule lui-même l'empreinte du jeu.
target_compile_definitions(rcheevos PUBLIC RC_DISABLE_LUA RC_CLIENT_SUPPORTS_HASH)

# --- L'exécutable ----------------------------------------------------------
set(NEXO_SOURCES
    # Le moteur : chargement des cores, image, son, manettes.
    src/main.cpp
    src/App.cpp
    src/Core.cpp
    src/CoreOptions.cpp
    src/Cheats.cpp
    src/Achievements.cpp
    src/SaveFiles.cpp
    src/Lang.cpp
    src/Arabic.cpp
    src/Remaps.cpp
    src/Rewind.cpp
    src/ExternalProcess.cpp
    src/ExternalInstaller.cpp
    src/ExternalSetup.cpp
    src/Video.cpp
    src/VulkanRender.cpp
    src/Audio.cpp
    src/VoiceChat.cpp
    src/Discord.cpp
    src/CoreUpdater.cpp
    src/AppUpdater.cpp
    src/Input.cpp
    src/UiSounds.cpp
    # Les données : jeux, BIOS, réglages, historique.
    src/Library.cpp
    src/PcGames.cpp
    src/Shortcuts.cpp
    src/UserData.cpp
    src/OnlineLog.cpp
    src/Settings.cpp
    src/Bios.cpp
    src/Archive.cpp
    src/LibraryTools.cpp
    src/PortableCopy.cpp
    src/Speedrun.cpp
    src/VideoRecorder.cpp
    src/SpeedrunCom.cpp
    src/FileDialogs.cpp
    src/Hash.cpp
    src/FileHasher.cpp
    src/Trash.cpp
    # Le jeu en ligne (sans serveur central).
    src/net/Socket.cpp
    src/net/Crypto.cpp
    src/net/Relay.cpp
    src/net/Url.cpp
    src/net/Stun.cpp
    src/net/ConnectionTest.cpp
    src/net/Upnp.cpp
    src/net/InviteCode.cpp
    src/net/Session.cpp
    src/net/Netplay.cpp
    src/net/LinkPlay.cpp
    src/net/LinkTunnel.cpp
    src/net/Http.cpp
    # Le scraping : jaquettes et informations des jeux (sources libretro).
    src/scrape/GameDatabase.cpp
    src/scrape/Scraper.cpp
    # L'interface (le design est dans src/ui/).
    src/Ui.cpp
    src/ui/Theme.cpp
    src/ui/Themes.cpp
    src/ui/Draw.cpp
    src/ui/Widgets.cpp
    src/ui/Covers.cpp
    src/ui/VideoPreview.cpp
    src/ui/AchievementPopup.cpp
    src/ui/Common.cpp
    src/ui/Shell.cpp
    src/ui/HomeScreen.cpp
    src/ui/LibraryScreen.cpp
    src/ui/GameScreen.cpp
    src/ui/AddGamesScreen.cpp
    src/ui/BiosScreen.cpp
    src/ui/FriendsScreen.cpp
    src/ui/SettingsScreen.cpp
    src/ui/SpeedrunScreen.cpp
    src/ui/RecapScreen.cpp
    src/ui/WelcomeScreen.cpp
    src/ui/PauseMenu.cpp
    src/ui/BigPictureScreen.cpp
)
if(ANDROID)
    # Ce qui ne sert que sous Windows (émulateurs externes, Discord, mise à
    # jour de l'exe, vidéos Media Foundation...) est remplacé par src/android/.
    list(REMOVE_ITEM NEXO_SOURCES
        src/ExternalProcess.cpp src/ExternalSetup.cpp src/Discord.cpp src/AppUpdater.cpp
        src/VideoRecorder.cpp src/Trash.cpp src/Archive.cpp src/net/Http.cpp src/net/Crypto.cpp)
    list(APPEND NEXO_SOURCES
        src/android/Jni.cpp
        src/android/Archive.cpp
        src/android/Http.cpp
        src/android/Crypto.cpp
        src/Stubs.cpp
        src/ui/TouchPad.cpp)
    # Android charge l'application comme une bibliothèque : libmain.so.
    add_library(emulateur SHARED ${NEXO_SOURCES})
    set_target_properties(emulateur PROPERTIES OUTPUT_NAME main)
elseif(APPLE)
    # macOS : même principe qu'Android, avec des équivalents propres au Mac
    # (src/mac/) : libcurl pour les téléchargements, CommonCrypto pour le
    # chiffrement, /usr/bin/tar pour les .zip, la Corbeille du Finder.
    list(REMOVE_ITEM NEXO_SOURCES
        src/ExternalProcess.cpp src/ExternalSetup.cpp src/Discord.cpp src/AppUpdater.cpp
        src/VideoRecorder.cpp src/Trash.cpp src/Archive.cpp src/net/Http.cpp src/net/Crypto.cpp)
    list(APPEND NEXO_SOURCES
        src/mac/Archive.cpp
        src/mac/Http.cpp
        src/mac/Crypto.cpp
        src/mac/Trash.mm
        src/Stubs.cpp
        src/ui/TouchPad.cpp)
    # MACOSX_BUNDLE : le programme est rangé dans un « paquet » NexoRetro.app
    # (un dossier que le Finder montre comme une seule application) :
    #   NexoRetro.app/Contents/MacOS/NexoRetro      le programme
    #   NexoRetro.app/Contents/Resources/assets/    polices, langues, logos
    #   NexoRetro.app/Contents/Info.plist           sa carte d'identité
    add_executable(emulateur MACOSX_BUNDLE ${NEXO_SOURCES})
    set_target_properties(emulateur PROPERTIES
        OUTPUT_NAME NexoRetro
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/installateur/mac/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER org.nexoretro.app
        MACOSX_BUNDLE_BUNDLE_NAME "Nexo Retro"
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
    find_package(CURL REQUIRED) # libcurl, fournie avec macOS
    target_link_libraries(emulateur PRIVATE CURL::libcurl "-framework Foundation")
else()
    list(APPEND NEXO_SOURCES src/app.rc src/ui/TouchPad.cpp)
    add_executable(emulateur ${NEXO_SOURCES})
    # Le fichier produit s'appelle NexoRetro.exe (la cible garde son nom court).
    # WIN32_EXECUTABLE : une application « fenêtrée » de Windows. Sans ça,
    # Windows ouvre aussi une fenêtre de terminal noire à chaque lancement.
    # (SDL_main.h, dans main.cpp, fait le lien entre WinMain et notre main().)
    set_target_properties(emulateur PROPERTIES OUTPUT_NAME NexoRetro WIN32_EXECUTABLE TRUE)
endif()
target_include_directories(emulateur PRIVATE third_party/libretro third_party/stb)
target_link_libraries(emulateur PRIVATE ${NEXO_SDL} nexo_gl imgui miniupnpc::miniupnpc Vulkan::Headers opus rcheevos qrcodegen)
if(WIN32)
    # ws2_32 : les sockets de Windows ; iphlpapi : la liste des cartes réseau ;
    # winhttp : les téléchargements HTTPS (scraping) ; bcrypt : l'empreinte
    # SHA-256 qui vérifie les mises à jour de l'application ; mfplat, mfreadwrite,
    # mfuuid : Media Foundation, l'encodeur vidéo de Windows (vidéos des speedruns).
    target_link_libraries(emulateur PRIVATE ws2_32 iphlpapi winhttp bcrypt mfplat mfreadwrite mfuuid)
endif()
if(ANDROID)
    # android : fenêtres et ressources du système ; log : le journal (logcat).
    target_link_libraries(emulateur PRIVATE android log)
endif()
# La version du programme (celle de project() en haut de ce fichier), connue
# du code sous le nom NEXO_VERSION : la mise à jour automatique la compare à
# celle des versions publiées sur GitHub.
target_compile_definitions(emulateur PRIVATE NEXO_VERSION="${PROJECT_VERSION}")

if(NOT ANDROID)
# --- Mini-core de test du jeu en ligne (voir tools/testcore/) ---------------
add_library(netplay_test_libretro SHARED tools/testcore/testcore.cpp tools/testcore/linktest.cpp)
target_include_directories(netplay_test_libretro PRIVATE third_party/libretro)
if(WIN32)
    target_link_libraries(netplay_test_libretro PRIVATE ws2_32)
endif()
set_target_properties(netplay_test_libretro PROPERTIES PREFIX "" CXX_STANDARD 20)

# --- Mini-core de test du rendu Vulkan (voir tools/testcore/vulkantest.cpp) ---
add_library(vulkan_test_libretro SHARED tools/testcore/vulkantest.cpp)
target_include_directories(vulkan_test_libretro PRIVATE third_party/libretro)
target_link_libraries(vulkan_test_libretro PRIVATE Vulkan::Headers)
set_target_properties(vulkan_test_libretro PROPERTIES PREFIX "" CXX_STANDARD 20)
if(MSVC)
    target_compile_options(netplay_test_libretro PRIVATE /utf-8 /W4)
endif()
endif() # NOT ANDROID

# Les polices (assets/) sont copiées à côté de l'exécutable après chaque compilation.
# (Android : le projet Gradle les met dans l'APK, voir android/app/build.gradle.)
# (macOS : dans NexoRetro.app/Contents/Resources, là où SDL_GetBasePath les cherche.)
if(APPLE)
    add_custom_command(TARGET emulateur POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_BUNDLE_CONTENT_DIR:emulateur>/Resources/assets
    )
elseif(NOT ANDROID)
    add_custom_command(TARGET emulateur POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:emulateur>/assets
    )
endif()

if(MSVC)
    # /utf-8 : les sources contiennent des accents.
    # /W4 : beaucoup d'avertissements, utile pour apprendre.
    target_compile_options(emulateur PRIVATE /utf-8 /W4 /permissive-)
else()
    target_compile_options(emulateur PRIVATE -Wall -Wextra)
endif()
