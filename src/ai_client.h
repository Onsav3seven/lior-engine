#pragma once
// Cliente de IA — conversa com qualquer API compativel com OpenAI
// (ChatGPT, DeepSeek, Groq, OpenRouter...) ou servidores locais
// gratuitos como Ollama e LM Studio. HTTP via WinHTTP (biblioteca do Windows).
#include <string>
#include <utility>
#include <vector>

namespace lior {

struct AiSettings {
    std::string baseUrl = "http://127.0.0.1:11434/v1"; // padrao: Ollama local
    std::string model = "llama3.2";
    std::string apiKey; // vazio para servidores locais
    int timeoutSec = 120;
};

// messages: pares (role, content). Retorna o texto da IA ou vazio + err.
std::string aiChat(const AiSettings& settings,
                   const std::vector<std::pair<std::string, std::string>>& messages,
                   std::string* err);

} // namespace lior
