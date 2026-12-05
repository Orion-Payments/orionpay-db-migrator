#include <iostream>
#include <fstream>
#include <chrono>
#include <format>
#include <string>
#include <memory>
#include <libpq-fe.h>
#include <nlohmann/json.hpp>
#include <filesystem>

using json = nlohmann::json;

// Wrapper RAII para a conexão do PostgreSQL
struct PGconnDeleter {
    void operator()(PGconn* conn) const {
        if (conn) {
            PQfinish(conn);
        }
    }
};
using UniquePGconn = std::unique_ptr<PGconn, PGconnDeleter>;

// Wrapper RAII para os resultados do PostgreSQL
struct PGresultDeleter {
    void operator()(PGresult* res) const {
        if (res) {
            PQclear(res);
        }
    }
};
using UniquePGresult = std::unique_ptr<PGresult, PGresultDeleter>;

int main(int argc, char* argv[]) {
    // Busca pelo arquivo config.json
    // Opcionalmente tenta encontrar na raiz do projeto (como fallback),
    // útil dependendo de onde e de como foi chamado.

    std::string config_path = "config.json";

    // Tenta encontrar baseando-se no diretório de execução
    if (!std::filesystem::exists(config_path)) {
        // Tenta pelo diretório pai (útil se executado do cmake-build-debug, etc.)
        if (std::filesystem::exists("../config.json")) {
             config_path = "../config.json";
        }
    }

    std::ifstream config_file(config_path);
    if (!config_file.is_open()) {
        std::cerr << "[ERRO] Não foi possível abrir o arquivo '" << config_path
                  << "'. Diretório atual de execução: "
                  << std::filesystem::current_path() << "\n";
        return 1;
    }

    json config;
    try {
        config_file >> config;
    } catch (const json::parse_error& e) {
        std::cerr << "[ERRO] Erro ao fazer parse do arquivo '" << config_path << "': " << e.what() << "\n";
        return 1;
    }

    std::string connection_string;
    try {
        connection_string = config["database"]["connection_string"].get<std::string>();
    } catch (const json::exception& e) {
        std::cerr << "[ERRO] Falha ao extrair 'database.connection_string' do json: " << e.what() << "\n";
        return 1;
    }

    // Inicializar a conexão com a string lida do JSON
    UniquePGconn conn(PQconnectdb(connection_string.c_str()));

    if (PQstatus(conn.get()) != CONNECTION_OK) {
        std::cerr << "[ERRO] Falha na conexão com o banco de dados: "
                  << PQerrorMessage(conn.get()) << "\n";
        return 1;
    }

    std::cout << "[INFO] Conexão nativa com o PostgreSQL estabelecida com sucesso.\n";

    // Captura o dia atual utilizando as funcionalidades de data do C++20
    auto now = std::chrono::system_clock::now();
    auto today = std::chrono::floor<std::chrono::days>(now);

    // Iterar para D0 (Hoje), D+1 (Amanhã) e D+2 (Depois de amanhã)
    for (int i = 0; i < 3; ++i) {
        auto current_day = today + std::chrono::days(i);
        auto next_day = current_day + std::chrono::days(1);

        std::chrono::year_month_day ymd_current{current_day};
        std::chrono::year_month_day ymd_next{next_day};

        int year = static_cast<int>(ymd_current.year());
        unsigned month = static_cast<unsigned>(ymd_current.month());
        unsigned day = static_cast<unsigned>(ymd_current.day());

        int next_year = static_cast<int>(ymd_next.year());
        unsigned next_month = static_cast<unsigned>(ymd_next.month());
        unsigned next_day_val = static_cast<unsigned>(ymd_next.day());

        // Formata os nomes das tabelas de acordo com o padrão: public.transactions_y[ANO]m[MES]d[DIA]
        std::string table_name = std::format("switch.transactions_y{:04d}m{:02d}d{:02d}", year, month, day);

        // Formata os valores da restrição (range) da partição
        std::string from_date = std::format("{:04d}-{:02d}-{:02d} 00:00:00+00", year, month, day);
        std::string to_date = std::format("{:04d}-{:02d}-{:02d} 00:00:00+00", next_year, next_month, next_day_val);

        // DDL Declarativo e Idempotente
        std::string query = std::format(
            "CREATE TABLE IF NOT EXISTS {} PARTITION OF switch.transactions "
            "FOR VALUES FROM ('{}') TO ('{}');",
            table_name, from_date, to_date
        );

        std::cout << "[INFO] Preparando execução de DDL para " << table_name << "...\n";

        // Executa a Query (Utilizando std::unique_ptr para garantir limpeza segura do resultado via RAII)
        UniquePGresult res(PQexec(conn.get(), query.c_str()));

        if (PQresultStatus(res.get()) != PGRES_COMMAND_OK) {
            std::cerr << "[ERRO] Falha ao criar a partição " << table_name << ".\n"
                      << "Detalhes: " << PQerrorMessage(conn.get()) << "\n";
            return 1;
        }

        std::cout << "[SUCESSO] Partição " << table_name << " criada (ou já existia) com sucesso.\n";
    }

    std::cout << "[INFO] Processo de migração de partições finalizado.\n";

    return 0;
}