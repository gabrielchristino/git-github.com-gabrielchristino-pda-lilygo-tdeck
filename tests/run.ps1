$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $projectRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    $testPython = Join-Path $env:USERPROFILE '.platformio/penv/Scripts/python.exe'
    if (!(Test-Path -LiteralPath $testPython)) { $testPython = 'python' }
    & $testPython tests/flash_layout_test.py
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes do layout de flash.' }
    & $testPython tools/ai/check_assets.py
    if ($LASTEXITCODE -ne 0) { throw 'Falha na integridade do modelo atual.' }
    & g++ -O2 -std=c++11 -Wall -Wextra -Werror -I include tests/intent_pt_test.cpp src/core/intent_pt.cpp -o build/intent_pt_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes do classificador PT.' }
    & ./build/intent_pt_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes do classificador PT.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/bluetooth_test.cpp src/core/bluetooth.cpp -o build/bluetooth_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes Bluetooth.' }
    & ./build/bluetooth_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes Bluetooth.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I tests/fakes_ble -I include -I src tests/bluetooth_peers_test.cpp src/hal/bluetooth.cpp src/core/bluetooth.cpp -o build/bluetooth_peers_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes dos destinos BLE.' }
    & ./build/bluetooth_peers_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes dos destinos BLE.' }
    & $testPython tools/assets/build_assets.py
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao montar os dados do mapa.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/assets_test.cpp src/core/assets.cpp -o build/assets_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes dos dados separados.' }
    & ./build/assets_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes dos dados separados.' }
    & g++ -O2 -std=c++11 -Wall -Wextra -Werror -I include tests/map_update_test.cpp src/core/map_update.cpp src/core/assets.cpp -o build/map_update_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes do mapa pelo celular.' }
    & ./build/map_update_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes do mapa pelo celular.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/map_test.cpp src/core/map.cpp src/core/map_addresses.cpp src/core/assets.cpp -o build/map_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes do mapa.' }
    & ./build/map_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes do mapa.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/map_encoding_test.cpp src/core/map.cpp src/core/assets.cpp -o build/map_encoding_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes da compactação do mapa.' }
    & ./build/map_encoding_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha na equivalência dos dados compactados.' }
    # TinyGPSPlus intentionally falls through from comma to term terminators.
    & g++ -std=c++11 -Wall -Wextra -Werror -Wno-implicit-fallthrough -DARDUINO=10800 -I tests/fakes -I src -I include -I vendor/TinyGPSPlus/src tests/gps_test.cpp src/hal/gps.cpp src/core/datetime.cpp vendor/TinyGPSPlus/src/TinyGPS++.cpp -o build/gps_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes GPS.' }
    & ./build/gps_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes GPS.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/input_test.cpp src/core/input.cpp -o build/input_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes de entrada.' }
    & ./build/input_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes de entrada.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I tests/fakes_audio -I src tests/audio_test.cpp src/hal/audio.cpp -o build/audio_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes de audio.' }
    & ./build/audio_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes de audio.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/core_test.cpp src/core/model.cpp src/core/datetime.cpp src/core/storage.cpp src/core/expression.cpp src/core/system.cpp src/core/games.cpp src/core/more_games.cpp -o build/core_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes do sistema.' }
    & ./build/core_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes do sistema.' }
    $assistant = 'assistant', 'assistant_talk', 'assistant_follow', 'language', 'companion', 'weather', 'update', 'messages', 'sync', 'json', 'calendar_math', 'model', 'datetime', 'storage', 'expression', 'system', 'games', 'more_games' | ForEach-Object { "src/core/$_.cpp" }
    & g++ -std=c++11 -DPDA_CHAT -Wall -Wextra -Werror -I include tests/assistant_test.cpp src/apps/catalog.cpp $assistant -o build/assistant_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes dos serviços do chat.' }
    & ./build/assistant_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes dos serviços do chat.' }
    & g++ -std=c++11 -DPDA_CHAT -Wall -Wextra -Werror -I include tests/assistant_requests.cpp src/apps/catalog.cpp $assistant -o build/assistant_requests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar os pedidos do dia a dia.' }
    & ./build/assistant_requests.exe tests/assistant/dev.txt tests/assistant/held_out.txt tests/assistant/messages_dev.txt tests/assistant/messages_held.txt
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos pedidos do dia a dia.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/calendar_math_test.cpp src/core/calendar_math.cpp src/core/datetime.cpp -o build/calendar_math_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes dos calculos de calendario.' }
    & ./build/calendar_math_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos calculos de calendario.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/games_test.cpp tests/more_games_test.cpp src/core/games.cpp src/core/more_games.cpp src/core/model.cpp src/core/storage.cpp src/core/datetime.cpp -o build/games_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes dos jogos.' }
    & ./build/games_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes dos jogos.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/companion_test.cpp src/core/json.cpp src/core/secure_link.cpp src/core/sync.cpp src/core/companion.cpp src/core/weather.cpp src/core/update.cpp src/core/messages.cpp src/core/model.cpp src/core/datetime.cpp src/core/storage.cpp src/core/system.cpp src/core/games.cpp src/core/more_games.cpp -lbcrypt -o build/companion_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes da conexão com o celular.' }
    & ./build/companion_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes da conexão com o celular.' }
    & g++ -std=c++11 -Wall -Wextra -Werror -I include tests/update_test.cpp src/core/json.cpp src/core/secure_link.cpp src/core/sync.cpp src/core/companion.cpp src/core/weather.cpp src/core/update.cpp src/core/messages.cpp src/core/model.cpp src/core/datetime.cpp src/core/storage.cpp src/core/system.cpp src/core/games.cpp src/core/more_games.cpp -o build/update_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar testes da atualização.' }
    & ./build/update_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha nos testes da atualização.' }
    # O PDA simulado usado pelos testes do aplicativo do celular (TDeckLinkTest).
    & g++ -O2 -static -std=c++11 -Wall -Wextra -Werror -I include tests/companion_host.cpp src/core/json.cpp src/core/secure_link.cpp src/core/sync.cpp src/core/companion.cpp src/core/weather.cpp src/core/update.cpp src/core/map_update.cpp src/core/assets.cpp src/core/messages.cpp src/core/model.cpp src/core/datetime.cpp src/core/storage.cpp src/core/system.cpp src/core/games.cpp src/core/more_games.cpp -lbcrypt -o build/companion_host.exe
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar o PDA simulado.' }
} finally {
    Pop-Location
}
