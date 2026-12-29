#include "pda/catalog.h"
namespace pda {
const AppInfo apps[] = {
    {AppId::Agenda, "Agenda", "Compromissos e lembretes", nullptr},
    {AppId::Calendar, "Calendário", "Vista mensal da agenda", nullptr},
    {AppId::Notes, "Notas", "Texto com salvamento automático", nullptr},
    {AppId::Draw, "Desenho", "Caneta, borracha e arquivos", nullptr},
    {AppId::Clock, "Relógio", "Hora, cronômetro e temporizador", nullptr},
    {AppId::Contacts, "Contatos", "Nome, telefone, email e notas", nullptr},
    {AppId::Calculator, "Calculadora", "Expressões e parênteses", nullptr},
    {AppId::Sheet, "Planilha", "Grade A1:Z100 com fórmulas", nullptr},
    {AppId::InputTest, "Diagnóstico", "Bateria, GPS e entradas", nullptr},
    {AppId::Settings, "Ajustes", "Memória, brilho, energia e SD", nullptr},
    {AppId::Games, "Jogos", "10 jogos e puzzles pelo teclado", nullptr},
    {AppId::Map, "Mapa", "Marginal Pinheiros / vetores offline", nullptr},
    {AppId::Bluetooth, "Bluetooth", "Teclado e mouse para PC ou celular", nullptr},
#ifdef PDA_CHAT
    {AppId::Chat, "Assistente", "Chat local experimental", nullptr},
#endif
    {AppId::Phone, "Celular", "Música, conexão e dados do ecossistema", "musica conexao"},
    {AppId::Sms, "Mensagens", "WhatsApp, SMS e avisos do celular", "sms whatsapp avisos"},
    {AppId::Weather, "Clima", "Agora, hora a hora e próximos dias", nullptr},
};
const size_t appCount = sizeof(apps) / sizeof(apps[0]);
}
