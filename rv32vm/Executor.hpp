#pragma once
#include "Platform.hpp"

class Machine;

class Executor
{
public:
    Executor() = delete;
    ~Executor() = delete;
    Executor(const Executor&) = delete;
    Executor& operator=(const Executor&) = delete;

    // Immediates
    static void execLUI(Machine& cpu, Word instr);
    static void execAUIPC(Machine& cpu, Word instr);

    // I type
    static void execADDI(Machine& cpu, Word instr);
    static void execSLTI(Machine& cpu, Word instr);
    static void execSLTIU(Machine& cpu, Word instr);
    static void execXORI(Machine& cpu, Word instr);
    static void execORI(Machine& cpu, Word instr);
    static void execANDI(Machine& cpu, Word instr);
    static void execSLLI(Machine& cpu, Word instr);
    static void execSRLI(Machine& cpu, Word instr);
    static void execSRAI(Machine& cpu, Word instr);

    // R type
    static void execADD(Machine& cpu, Word instr);
    static void execSUB(Machine& cpu, Word instr);
    static void execSLL(Machine& cpu, Word instr);
    static void execSLT(Machine& cpu, Word instr);
    static void execSLTU(Machine& cpu, Word instr);
    static void execXOR(Machine& cpu, Word instr);
    static void execSRL(Machine& cpu, Word instr);
    static void execSRA(Machine& cpu, Word instr);
    static void execOR(Machine& cpu, Word instr);
    static void execAND(Machine& cpu, Word instr);

    // Others
    static void execFENCE(Machine& cpu, Word instr);
    static void execFENCEI(Machine& cpu, Word instr);

    // CSR
    static void execCSRRW(Machine& cpu, Word instr);
    static void execCSRRS(Machine& cpu, Word instr);
    static void execCSRRC(Machine& cpu, Word instr);
    static void execCSRRWI(Machine& cpu, Word instr);
    static void execCSRRSI(Machine& cpu, Word instr);
    static void execCSRRCI(Machine& cpu, Word instr);

    // System
    static void execECALL(Machine& cpu);
    static void execEBREAK(Machine& cpu, Word instr);
    static void execMRET(Machine& cpu, Word instr);
    static void execWFI(Machine& cpu, Word instr);
    static void execSFENCEVMA(Machine& cpu, Word instr);

    // Load
    static void execLB(Machine& cpu, Word instr);
    static void execLH(Machine& cpu, Word instr);
    static void execLW(Machine& cpu, Word instr);
    static void execLBU(Machine& cpu, Word instr);
    static void execLHU(Machine& cpu, Word instr);

    // Store
    static void execSB(Machine& cpu, Word instr);
    static void execSH(Machine& cpu, Word instr);
    static void execSW(Machine& cpu, Word instr);

    // Jump
    static void execJAL(Machine& cpu, Word instr);
    static void execJALR(Machine& cpu, Word instr);

    // Branch
    static void execBEQ(Machine& cpu, Word instr);
    static void execBNE(Machine& cpu, Word instr);
    static void execBLT(Machine& cpu, Word instr);
    static void execBGE(Machine& cpu, Word instr);
    static void execBLTU(Machine& cpu, Word instr);
    static void execBGEU(Machine& cpu, Word instr);

    // M Extension
    static void execMUL(Machine& cpu, Word instr);
    static void execMULH(Machine& cpu, Word instr);
    static void execMULHSU(Machine& cpu, Word instr);
    static void execMULHU(Machine& cpu, Word instr);
    static void execDIV(Machine& cpu, Word instr);
    static void execDIVU(Machine& cpu, Word instr);
    static void execREM(Machine& cpu, Word instr);
    static void execREMU(Machine& cpu, Word instr);

    // A Extension
    static void execLR(Machine& cpu, Word instr);
    static void execSC(Machine& cpu, Word instr);
    static void execAMOSWAP(Machine& cpu, Word instr);
    static void execAMOADD(Machine& cpu, Word instr);
    static void execAMOXOR(Machine& cpu, Word instr);
    static void execAMOAND(Machine& cpu, Word instr);
    static void execAMOOR(Machine& cpu, Word instr);
    static void execAMOMIN(Machine& cpu, Word instr);
    static void execAMOMAX(Machine& cpu, Word instr);
    static void execAMOMINU(Machine& cpu, Word instr);
    static void execAMOMAXU(Machine& cpu, Word instr);

private:
    enum class CSROp
    {
        Write,
        Set,
        Clear
    };

    static void accessCSR(Machine& cpu, Word instr, Word operand, CSROp op);
    static void execAMO(Machine& cpu, Word instr, Word (*combine)(Word old, Word operand));
};
