#pragma once

#include <cstring>

struct DtcInfo {
    const char* code;
    const char* shortName;
    const char* detail;
};

namespace DtcLookup {

static const DtcInfo DTC_TABLE[] = {
    // Fase, Rotacao e Ignicao
    { "P0335", "Sensor de Rotacao (CKP)",      "Sinal ausente ou falha no circuito do sensor do virabrequim. Verifique sensor, roda fonica e chicote." },
    { "P0336", "Faixa/Desempenho CKP",         "Sinal intermitente ou fora de sincronismo no sensor de rotacao (CKP)." },
    { "P0340", "Sensor de Fase (CMP)",         "Falha no circuito do sensor de posicao do comando de valvulas. Verifique conector, chicote ou sensor." },
    { "P0341", "Faixa/Desempenho Fase (CMP)",  "Sinal fora de faixa ou sincronismo incorreto entre comando e virabrequim." },
    { "P0300", "Falha Ignicao Aleatoria",      "Multiplos cilindros falhando (misfire). Verifique velas, cabos, bobina, bicos ou pressao de combustivel." },
    { "P0301", "Falha Ignicao Cilindro 1",     "Misfire detectado no cilindro 1. Verifique vela, cabo/bobina ou bico injetor 1." },
    { "P0302", "Falha Ignicao Cilindro 2",     "Misfire detectado no cilindro 2. Verifique vela, cabo/bobina ou bico injetor 2." },
    { "P0303", "Falha Ignicao Cilindro 3",     "Misfire detectado no cilindro 3. Verifique vela, cabo/bobina ou bico injetor 3." },
    { "P0304", "Falha Ignicao Cilindro 4",     "Misfire detectado no cilindro 4. Verifique vela, cabo/bobina ou bico injetor 4." },
    { "P0325", "Sensor de Detonacao",          "Falha no circuito do sensor de detonacao (knock). Verifique torque de aperto e chicote." },
    { "P0351", "Bobina de Ignicao A",          "Falha no circuito primario/secundario da bobina A (cilindros 1/4)." },
    { "P0352", "Bobina de Ignicao B",          "Falha no circuito primario/secundario da bobina B (cilindros 2/3)." },

    // Ar, MAP, Borboleta e Temperaturas
    { "P0105", "Sensor MAP (Pressao)",         "Falha eletrica no circuito do sensor de pressao absoluta do coletor (MAP)." },
    { "P0106", "Faixa/Desempenho MAP",         "Leitura de pressao do coletor incoerente com borboleta/RPM. Verifique entrada falsa de ar." },
    { "P0107", "MAP Tensao Baixa",             "Sinal do sensor MAP abaixo do minimo esperado (curto ao terra ou circuito aberto)." },
    { "P0108", "MAP Tensao Alta",              "Sinal do sensor MAP acima do maximo esperado (curto ao positivo)." },
    { "P0110", "Sensor Temp. Ar Adm. (IAT)",   "Falha no circuito do sensor de temperatura do ar admitido (integrado ao MAP)." },
    { "P0112", "Temp. Ar Adm. Baixa (Alta T)", "Sinal IAT indica temperatura muito alta / curto ao terra." },
    { "P0113", "Temp. Ar Adm. Alta (Aberto)",  "Circuito aberto no sensor IAT (leitura travada em -40 C)." },
    { "P0115", "Sensor Temp. Agua (ECT)",      "Falha no circuito do sensor de temperatura do liquido de arrefecimento." },
    { "P0117", "Temp. Agua Sinal Baixo",       "Curto ao terra no sensor de temperatura do motor (ECT)." },
    { "P0118", "Temp. Agua Sinal Alto",        "Circuito aberto ou desconectado no sensor de temperatura do motor (ECT)." },
    { "P0120", "Sensor Borboleta (TPS A)",     "Falha no circuito do potenciometro 1 do corpo de borboleta eletronico." },
    { "P0121", "Faixa/Desempenho TPS A",       "Correlacao incorreta na pista 1 do corpo de borboleta. Verifique sujeira ou atuador." },
    { "P0220", "Sensor Borboleta (TPS B)",     "Falha na pista 2 do sensor de posicao da borboleta." },
    { "P0505", "Controle Marcha Lenta",        "Erro no controle de rotacao em marcha lenta. Verifique limpeza da borboleta e entradas de ar." },

    // Sondas Lambda, Mistura e Injetores
    { "P0130", "Sonda Lambda Pre-Cat",         "Falha no circuito do sensor de oxigenio 1 (antes do catalisador)." },
    { "P0135", "Aquecedor Sonda Pre-Cat",      "Falha na resistencia de aquecimento da sonda lambda pre-catalisador." },
    { "P0136", "Sonda Lambda Pos-Cat",         "Falha no circuito do sensor de oxigenio 2 (apos o catalisador)." },
    { "P0141", "Aquecedor Sonda Pos-Cat",      "Falha na resistencia de aquecimento da sonda lambda pos-catalisador." },
    { "P0170", "Ajuste de Combustivel",        "Erro no ajuste de mistura (Fuel Trim Banco 1). Verifique combustivel, bicos ou sonda." },
    { "P0171", "Mistura Pobre (Banco 1)",      "Excesso de ar ou falta de combustivel. Verifique entrada de ar falsa, bomba, filtro ou bicos." },
    { "P0172", "Mistura Rica (Banco 1)",       "Excesso de combustivel. Verifique bico gotejando, pressao alta, sonda ou regulador." },
    { "P0201", "Injetor Cilindro 1",           "Circuito aberto ou curto no bico injetor do cilindro 1." },
    { "P0202", "Injetor Cilindro 2",           "Circuito aberto ou curto no bico injetor do cilindro 2." },
    { "P0203", "Injetor Cilindro 3",           "Circuito aberto ou curto no bico injetor do cilindro 3." },
    { "P0204", "Injetor Cilindro 4",           "Circuito aberto ou curto no bico injetor do cilindro 4." },
    { "P0420", "Eficiencia Catalisador",       "Catalisador abaixo do limite de eficiencia (leitura da sonda pos-cat oscilando)." },
    { "P0443", "Valvula Purga Canister",       "Falha eletrica na valvula solenoide de purga do canister (EVAP)." },

    // Velocidade, Bateria, ECU e Cambio Dualogic
    { "P0500", "Sensor de Velocidade (VSS)",   "Sinal de velocidade do veiculo ausente (verifique sensor ABS / rede CAN)." },
    { "P0562", "Tensao Sistema Baixa",         "Tensao de bateria abaixo do limite normal. Verifique alternador, bateria e aterramentos." },
    { "P0563", "Tensao Sistema Alta",          "Sobretensao no sistema eletrico (>15.5V). Verifique regulador do alternador." },
    { "P0601", "Erro Memoria Interna ECU",     "Falha de checksum interno da central de injecao." },
    { "P0700", "Solicitacao MIL Dualogic",     "O modulo do cambio Dualogic solicitou acendimento da luz de anomalia." },
    { "P1120", "Posicao Borboleta / Pedal",    "Divergencia entre sensores do pedal do acelerador e corpo de borboleta (Fiat)." },
    { "P1135", "Pre-aquecimento Sonda Fiat",   "Falha no aquecimento da sonda lambda (codigo especifico Fiat)." },

    // Rede CAN
    { "U0001", "Barramento CAN Alta Veloc.",   "Falha de comunicacao na rede C-CAN entre modulos." },
    { "U0100", "Perda Comunicacao ECU",        "Sem comunicacao com o modulo de controle do motor." },
    { "U0121", "Perda Comunicacao ABS",        "Sem comunicacao com o modulo de freios ABS na rede CAN." },
    { "U0140", "Perda Comunicacao BCM",        "Sem comunicacao com o Body Computer (BCM) na rede CAN." },
    { "U1700", "Falha Rede CAN Body/Motor",    "Erro de comunicacao entre Body Computer e central do motor (Fiat)." }
};

inline DtcInfo lookup(const char* code) {
    if (code) {
        for (const auto& entry : DTC_TABLE) {
            if (std::strcmp(entry.code, code) == 0) {
                return entry;
            }
        }
    }

    // Smart generic fallback by OBD-II prefix
    if (code && code[0] == 'U') {
        return { code, "Falha Comunicacao CAN", "Erro de comunicacao entre modulos na rede CAN do veiculo." };
    }
    if (code && code[0] == 'C') {
        return { code, "Sistema Chassi / ABS", "Codigo relacionado a freios ABS, rodas ou direcao." };
    }
    if (code && code[0] == 'B') {
        return { code, "Carroceria / BCM", "Codigo relacionado a carroceria, painel ou airbag." };
    }
    if (code && code[0] == 'P' && code[1] == '0') {
        if (code[2] == '1' || code[2] == '2') {
            return { code, "Ar / Combustivel", "Falha no sistema de admissao, mistura ou injecao de combustivel." };
        }
        if (code[2] == '3') {
            return { code, "Ignicao / Fase", "Falha no sistema de ignicao, rotacao ou sincronismo do motor." };
        }
        if (code[2] == '4') {
            return { code, "Emissoes / Canister", "Falha no controle de emissoes, catalisador ou sistema EVAP." };
        }
        if (code[2] == '7') {
            return { code, "Cambio Dualogic", "Falha reportada no sistema de transmissao automatizada." };
        }
    }
    return { code ? code : "----", "Codigo ECU Generico", "Consulte a tabela OBD-II especifica da Fiat IAW 7GF." };
}

} // namespace DtcLookup
