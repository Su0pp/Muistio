{
  lib,
  stdenv,
  cmake,
  ninja,
  pkg-config,
  qt6,
  hunspell,
  hunspellDicts,
  libvoikko,
  voikko-fi,

  # Spelling dictionaries that come with it. Ones installed on the system are found too.
  dictionaries ? [ hunspellDicts.en_US ],
  withFinnish ? true,
}:

let
  qtParts = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtimageformats # WebP and more
    qt6.qtsvg
    qt6.qtwayland
  ];
  folders = prefix: lib.concatMapStringsSep ":" (part: "${lib.getBin part}/${prefix}") qtParts;
  hunspellPath = lib.makeSearchPath "share/hunspell" dictionaries;
  voikkoPath = lib.optionalString withFinnish "${voikko-fi}/share/voikko-fi";
in
stdenv.mkDerivation {
  pname = "muistio";
  # The version is in one place only
  version = builtins.head (
    builtins.match ".*project\\(muistio VERSION ([0-9.]+).*" (builtins.readFile ../CMakeLists.txt)
  );

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../.github/scripts/smoke-test.sh
      ../CMakeLists.txt
      ../data
      ../qml
      ../src
    ];
  };

  strictDeps = true;
  nativeBuildInputs = [
    cmake
    ninja
    pkg-config
    qt6.wrapQtAppsHook
  ];
  buildInputs = qtParts ++ [ hunspell ] ++ lib.optional withFinnish libvoikko;

  qtWrapperArgs =
    lib.optionals (dictionaries != [ ]) [
      "--suffix"
      "DICPATH"
      ":"
      hunspellPath
    ]
    ++ lib.optionals withFinnish [
      "--suffix"
      "VOIKKO_DICTIONARY_PATH"
      ":"
      voikkoPath
    ];

  # Starts it without a display, so that a missing part of Qt is noticed here
  doInstallCheck = true;
  installCheckPhase = ''
    runHook preInstallCheck
    $out/bin/muistio --version | grep -F "Muistio $version"
    sh ../.github/scripts/smoke-test.sh $out/bin/muistio
  ''
  + lib.optionalString withFinnish ''
    ls ${voikkoPath}/*/mor-* > /dev/null
  ''
  + ''
    runHook postInstallCheck
  '';

  # for the development shell
  passthru = {
    inherit hunspellPath voikkoPath;
    QT_PLUGIN_PATH = folders qt6.qtbase.qtPluginPrefix;
    NIXPKGS_QT6_QML_IMPORT_PATH = folders qt6.qtbase.qtQmlPrefix;
  };

  meta = {
    description = "Markdown notes app in Tokyo Night colours";
    homepage = "https://github.com/Su0pp/Muistio";
    license = lib.licenses.gpl3Only;
    mainProgram = "muistio";
    platforms = [
      "x86_64-linux"
      "aarch64-linux"
    ];
  };
}
