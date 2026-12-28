# Partições da flash

`partitions_ota.csv`, selecionado pela definição de placa, guarda duas cópias do
sistema, para [atualizar pelo celular](OTA.md) e voltar sozinho se a nova falhar.

| Área | Endereço | Tamanho |
| --- | --- | --- |
| Tabela | 0x8000 | setor de 4 KiB |
| NVS | 0x9000 | 20 KiB |
| otadata, qual cópia inicia | 0xe000 | 8 KiB |
| app0, sistema | 0x10000 | 3 MiB |
| app1, sistema | 0x310000 | 3 MiB |
| assets, mapa e emojis | 0x610000 | 6,5 MiB |
| Documentos LittleFS, rótulo spiffs | 0xc90000 | 3,375 MiB |
| Coredump | 0xff0000 | 64 KiB |

NVS, LittleFS e coredump têm os mesmos endereços e tamanhos dos layouts anteriores
(dois slots de 6,25 MiB; depois uma única `factory` de 12,5 MiB). O firmware ocupa
1,67 MB, 53% de uma cópia; `assets`, 5,56 MB. O bootloader não é regravado: o
instalado já tem a volta automática.

## Compilar e migrar

```powershell
python -m pip install --target .pio-tools/flash -r tools/requirements-flash.txt
./tools/flash.ps1 -Port COM4 -MigratePartitions
```

O esptool 4.8.1 fica isolado no projeto. A versão 4.5.1 incluída no PlatformIO
tem leitura USB muito lenta neste S3; o instalador de firmware não altera o
ambiente global nem a ferramenta usada na compilação. O Python do PlatformIO
pode ser usado no lugar de `python` se este não estiver no PATH.

O aparelho precisa estar executando o PDA para confirmar `PDA SAVE`. O script:

1. Compila e valida a tabela binária, checksum e tamanho da aplicação.
2. Solicita salvamento e lê a tabela instalada.
3. Aceita apenas os layouts anteriores conhecidos ou o novo, recusando outros.
4. Salva e verifica uma cópia dos 16 MiB em `backups/flash-DATA-HORA/`.
5. Grava a tabela, o sistema em `app0`, `assets` e o `otadata` que inicia `app0`.
6. Verifica o que gravou e compara bootloader, configurações, documentos e coredump
   com a cópia completa, por digest, antes de reiniciar.

A pasta contém a imagem anterior, manifesto com SHA-256 e os binários novos.
Backups incluem dados pessoais e configurações; são ignorados pelo Git.
Após migrar, as atualizações por cabo usam `./tools/flash.ps1 -Port COM4`, que só
regrava `assets` quando ele mudou (cerca de 40 s sem ele).
Sem a opção de migração, um layout divergente é recusado antes da escrita.

## Recuperação

Se ocorrer falha durante a escrita/verificação, a ferramenta mantém o aparelho
em modo de gravação e informa a pasta de recuperação. Corrija a causa antes de
prosseguir. Não use `erase_flash` nem grave um filesystem vazio.

Para restaurar integralmente a cópia anterior do mesmo aparelho, use esptool
do PlatformIO, substituindo porta e caminho pelo backup verificado:

```powershell
$pythonPath = Join-Path $env:USERPROFILE '.platformio/penv/Scripts/python.exe'
$esptoolPath = Join-Path $env:USERPROFILE '.platformio/packages/tool-esptoolpy/esptool.py'
& $pythonPath $esptoolPath --chip esp32s3 --port COM4 --before usb_reset --after hard_reset write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x0 'backups/flash-DATA-HORA/flash-before.bin'
```

Isso restaura também documentos e configurações ao instante do backup; mudanças
posteriores serão substituídas. É uma operação de recuperação, não atualização
cotidiana. Se o reset USB não responder, entre no modo de gravação físico da placa.

## Validação

`python tests/flash_layout_test.py` verifica checksum, layout desconhecido,
firmware maior que a partição, build antigo e exigência de migração explícita.

Migração física para este layout em 28/12/2026: 7 min 22 s, com backup completo
verificado antes da escrita. Configurações e documentos com digest idêntico ao do
backup; notas, contatos e compromissos conferidos depois do reinício.

Referência oficial do formato:
https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/partition-tables.html

Problema de desempenho da leitura USB nas ferramentas antigas:
https://github.com/espressif/esptool/issues/936
