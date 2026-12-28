// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <filesystem>
#include "Cartridge.h"
#include "Cartridge/ActionReplayMapper.h"
#include "Cartridge/ActionReplay2Mapper.h"
#include "Cartridge/ActionReplay3Mapper.h"
#include "Cartridge/ActionReplay4Mapper.h"
#include "Cartridge/AtomicPowerMapper.h"
#include "Cartridge/BISPlusMapper.h"
#include "Cartridge/BlackBoxV3Mapper.h"
#include "Cartridge/BlackBoxV4Mapper.h"
#include "Cartridge/BlackBoxV8Mapper.h"
#include "Cartridge/BlackBoxV9Mapper.h"
#include "Cartridge/BMPDataTurbo2000Mapper.h"
#include "Cartridge/C64GameSystemMapper.h"
#include "Cartridge/CaptureMapper.h"
#include "Cartridge/Comal80Mapper.h"
#include "Cartridge/DelaEP64Mapper.h"
#include "Cartridge/DelaEP7x8Mapper.h"
#include "Cartridge/DelaEP256Mapper.h"
#include "Cartridge/DiashowMakerMapper.h"
#include "Cartridge/DinamicMapper.h"
#include "Cartridge/DreanMapper.h"
#include "Cartridge/EasyCalcMapper.h"
#include "Cartridge/EasyFlashMapper.h"
#include "Cartridge/EpyxFastloadMapper.h"
#include "Cartridge/EXOSMapper.h"
#include "Cartridge/ExpertMapper.h"
#include "Cartridge/FinalCartridgeMapper.h"
#include "Cartridge/FinalCartridgeIIIMapper.h"
#include "Cartridge/FinalCartridgePlusMapper.h"
#include "Cartridge/Formel64Mapper.h"
#include "Cartridge/FreezeFrameMapper.h"
#include "Cartridge/FreezeMachineMapper.h"
#include "Cartridge/FreezeFrameMK2Mapper.h"
#include "Cartridge/FunPlayMapper.h"
#include "Cartridge/GameKillerMapper.h"
#include "Cartridge/GenericMapper.h"
#include "Cartridge/GMod2Mapper.h"
#include "Cartridge/HyperBasicMapper.h"
#include "Cartridge/IDE64Mapper.h"
#include "Cartridge/IEEE488Mapper.h"
#include "Cartridge/KCSPowerMapper.h"
#include "Cartridge/KingsoftMapper.h"
#include "Cartridge/Mach5Mapper.h"
#include "Cartridge/MagicDeskMapper.h"
#include "Cartridge/MagicDesk16Mapper.h"
#include "Cartridge/MagicFormelMapper.h"
#include "Cartridge/MAXBASICMapper.h"
#include "Cartridge/MikroAssemblerMapper.h"
#include "Cartridge/MultiMAXMapper.h"
#include "Cartridge/OceanMapper.h"
#include "Cartridge/PagefoxMapper.h"
#include "Cartridge/Partner64Mapper.h"
#include "Cartridge/Prophet64Mapper.h"
#include "Cartridge/ProtovisionMegabyterMapper.h"
#include "Cartridge/RetroReplayMapper.h"
#include "Cartridge/RexEP256Mapper.h"
#include "Cartridge/RexRAMFloppyMapper.h"
#include "Cartridge/RexUtilityMapper.h"
#include "Cartridge/RGCDMapper.h"
#include "Cartridge/RossMapper.h"
#include "Cartridge/SDBoxMapper.h"
#include "Cartridge/Silverrock128Mapper.h"
#include "Cartridge/SimonsBasicMapper.h"
#include "Cartridge/Snapshot64Mapper.h"
#include "Cartridge/StarDOSMapper.h"
#include "Cartridge/StructuredBasicMapper.h"
#include "Cartridge/SuperExplodeV5Mapper.h"
#include "Cartridge/SuperGamesMapper.h"
#include "Cartridge/SuperSnapshotV4Mapper.h"
#include "Cartridge/SuperSnapshotV5Mapper.h"
#include "Cartridge/SuperZaxxonMapper.h"
#include "Cartridge/TurtleGraphicsIIMapper.h"
#include "Cartridge/UniversalCartridge1Mapper.h"
#include "Cartridge/UniversalCartridge15Mapper.h"
#include "Cartridge/UniversalCartridge2Mapper.h"
#include "Cartridge/WarpSpeedMapper.h"
#include "Cartridge/WestermannMapper.h"
#include "Cartridge/ZippCode48Mapper.h"
#include "Bus.h"
#include "CPU.h"
#include "DataBusLatch.h"
#include "Vic.h"

Cartridge::Cartridge() :
    hasRAM(false),
    currentBank(0),
    bus(nullptr),
    cpu(nullptr),
    dataBus(nullptr),
    host(nullptr),
    traceMgr(nullptr),
    vic(nullptr),
    wiringMode(WiringMode::NONE),
    cartSize(0),
    exROMLine(true),
    gameLine(true),
    mapperType(CartridgeType::GENERIC)
{
    // defaults
    header.exROMLine = true;
    header.gameLine = true;

    cart_lo.resize(CART_LO_SIZE,0);
    cart_hi.resize(CART_HI_SIZE,0);
    cart_hi_e000.resize(CART_HI_E000_SIZE,0);
}

Cartridge::~Cartridge()
{
    saveCurrentPersistence();
}

void Cartridge::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("CART");
    wrtr.writeU32(2); // version

    // Dump Active bank
    wrtr.writeU16(currentBank);

    // Dump Wiring
    wrtr.writeU8(static_cast<uint8_t>(wiringMode));

    // Dump mapper type (so we can recreate it on load)
    wrtr.writeU16(static_cast<uint16_t>(mapperType));

    // Dump full CRT contents so we can rebuild chipSections/mapper on load
    wrtr.writeVectorU8(romData);

    wrtr.writeVectorU8(cart_lo);
    wrtr.writeVectorU8(cart_hi);
    wrtr.writeVectorU8(cart_hi_e000);

    // Dump GAME / EXROM
    wrtr.writeBool(gameLine);
    wrtr.writeBool(exROMLine);

    // Dump If cartridge has RAM
    wrtr.writeBool(hasRAM);
    if (hasRAM)
        wrtr.writeVectorU8(ramData);

    // Dump mapper by calling actual mapper's save state method
    if (mapper)
        mapper->saveState(wrtr);

    wrtr.endChunk();
}

bool Cartridge::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "CART", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 2)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU16(currentBank))  { rdr.exitChunkPayload(chunk); return false; }

    uint8_t wiringU8 = 0;
    if (!rdr.readU8(wiringU8))      { rdr.exitChunkPayload(chunk); return false; }
    wiringMode = static_cast<WiringMode>(wiringU8);

    // mapperType + romData
    uint16_t mapperU16 = 0;
    if (!rdr.readU16(mapperU16))    { rdr.exitChunkPayload(chunk); return false; }
    mapperType = static_cast<CartridgeType>(mapperU16);

    if (!rdr.readVectorU8(romData)) { rdr.exitChunkPayload(chunk); return false; }

    // Rebuild header + chipSections from romData
    chipSections.clear();
    hasRAM = false;
    cartSize = 0;

    if (romData.size() >= sizeof(header))
    {
        std::memcpy(&header, romData.data(), sizeof(header));
        if (!processChipSections()) { rdr.exitChunkPayload(chunk); return false; }
    }
    else
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    if (!rdr.readVectorU8(cart_lo))      { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readVectorU8(cart_hi))      { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readVectorU8(cart_hi_e000)) { rdr.exitChunkPayload(chunk); return false; }

    if (cart_lo.size() != CART_LO_SIZE || cart_hi.size() != CART_HI_SIZE || cart_hi_e000.size() != CART_HI_E000_SIZE)
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    // Read GAME/EXROM saved values (keeps exact wiring you had at save time)
    bool game = false, exrom = false;
    if (!rdr.readBool(game))            { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(exrom))           { rdr.exitChunkPayload(chunk); return false; }

    // Drive the actual PLA lines
    setGameLine(game);
    setExROMLine(exrom);

    // RAM snapshot
    if (!rdr.readBool(hasRAM))          { rdr.exitChunkPayload(chunk); return false; }
    if (hasRAM)
    {
        if (!rdr.readVectorU8(ramData)) { rdr.exitChunkPayload(chunk); return false; }
    }
    else
    {
        ramData.clear();
    }

    // recreate mapper NOW (before consuming subchunks)
    mapper.reset();
    mapper = createMapper(mapperType);
    if (mapper)
    {
        mapper->attachBusInstance(bus);
        mapper->attachCartridgeInstance(this);
    }

    if (mapperType == CartridgeType::IEEE_488)
    {
        auto* ieeeMapper = static_cast<IEEE488Mapper*>(mapper.get());

        if (!ieee488Bus)
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        if (!ieeeMapper->attachIEEE488BusInstance(ieee488Bus))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }
    }

    // Mapper subchunks (now it can actually load them)
    StateReader::Chunk sub{};
    while (rdr.nextChunk(sub))
    {
        bool handled = false;
        if (mapper) handled = mapper->loadState(sub, rdr);
        if (!handled) rdr.skipChunk(sub);
    }

    rdr.exitChunkPayload(chunk);

    // Apply mapping after load
    if (mapper)
    {
        if (!mapper->applyMappingAfterLoad())
            return false;
    }
    else
    {
        // Generic/no-mapper case
        if (!chipSections.empty())
        {
            if (!setCurrentBank(currentBank))
                return false;
        }
    }

    return true;
}

void Cartridge::reset()
{
    if (mapper)
    {
        // Reset cartridge hardware while preserving the attached image.
        mapper->reset();
    }
    else if (!chipSections.empty())
    {
        // Restore a mapperless cartridge's initial mapping.
        (void)loadIntoMemory();
    }
}

void Cartridge::clear()
{
    // Save battery-backed cartridge state before destroying the mapper.
    saveCurrentPersistence();
    persistencePath.clear();

    mapper.reset();

    chipSections.clear();
    romData.clear();
    ramData.clear();

    hasRAM = false;
    currentBank = 0;
    wiringMode = WiringMode::NONE;
    cartSize = 0;

    exROMLine = true;
    gameLine = true;

    mapperType = CartridgeType::GENERIC;

    std::memset(&header, 0, sizeof(header));
    header.exROMLine = true;
    header.gameLine = true;

    clearCartridge(cartLocation::LO);
    clearCartridge(cartLocation::HI);
    clearCartridge(cartLocation::HI_E000);
}

void Cartridge::requestWarmReset()
{
    if (host)
        host->requestWarmReset();
}

void Cartridge::requestColdReset()
{
    if (host)
        host->requestColdReset();
}

void Cartridge::requestCartridgeNMI()
{
    if (host)
        host->requestCartridgeNMI();
}

bool Cartridge::loadROM(const std::string& path)
{
    // Save and clear persistence
    saveCurrentPersistence();
    persistencePath.clear();

    // Clear everything first
    mapper.reset();
    chipSections.clear();
    romData.clear();
    ramData.clear();
    hasRAM = false;
    cartSize = 0;
    currentBank = 0;
    wiringMode = WiringMode::NONE;
    mapperType = CartridgeType::GENERIC;
    header.exROMLine = true;
    header.gameLine = true;
    exROMLine = true;
    gameLine = true;

    if (!(loadFile(path, romData)))
        throw std::runtime_error("Error: Unable to load the ROM file!");

    if (romData.size() < sizeof(header))
        return false;

    // Parse the header info
    std::memcpy(&header, romData.data(), sizeof(header));

    if (std::strncmp(header.magic, "C64 CARTRIDGE   ", sizeof(header.magic)) != 0)
        return false;

    // Now the header has passed basic validation.
    setExROMLine(header.exROMLine != 0);
    setGameLine(header.gameLine != 0);

    if (!processChipSections())
        return false;

    // Make sure we found at least one chip section
    if (chipSections.empty())
        return false;

    // Detect type of cartridge
    mapperType = detectType(swap16(header.CartridgeHardwareType));

    switch(mapperType)
    {
        case CartridgeType::ACTION_REPLAY: // Action Replay has KK RAM
            configureRAM(8192);
            break;
        case CartridgeType::KCS_POWER: // KCS Power has 128 bytes
            configureRAM(128);
            break;
        case CartridgeType::ATOMIC_POWER: // Atomic Power has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::EXPERT: // Expert has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::SUPER_SNAPSHOT_V5: // Super Snapshot V5 has 32K RAM
            configureRAM(32768);
            break;
        case CartridgeType::SUPER_SNAPSHOT_V4: // Super Snapshot V4 has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::ACTION_REPLAY_4: // Action Replay 4 has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::CAPTURE: // Capture has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::RETRO_REPLAY: // Retro Replay has 32K RAM
            configureRAM(32768);
            break;
        case CartridgeType::IDE64: // IDE64 has 32K RAM
            configureRAM(32768);
            break;
        case CartridgeType::PAGEFOX: // Pagefox has 32K RAM
            configureRAM(32768);
            break;
        case CartridgeType::MAX_BASIC: // MAX BASIC has 2K RAM
            configureRAM(2048);
            break;
        case CartridgeType::REX_RAM_FLOPPY: // Rex RAM-Floppy has 256K RAM
            configureRAM(256 * 1024);
            break;
        case CartridgeType::MULTIMAX: // MultiMAX has 2K RAM
            configureRAM(2048);
            break;
        case CartridgeType::PARTNER_64: // Partner 64 has 8K RAM
            configureRAM(8192);
            break;
        case CartridgeType::UNIVERSAL_CARTRIDGE_1:
            configureRAM(32768);
            break;
        case CartridgeType::UNIVERSAL_CARTRIDGE_15:
            configureRAM(32768);
            break;
        case CartridgeType::UNIVERSAL_CARTRIDGE_2:
            configureRAM(512 * 1024);
            break;
        default:
            break;
    }

    // Create mapper (or nullptr for UNKNOWN => “no mapper”)
    mapper = createMapper(mapperType);

    // Choose a sane initial bank (bank 0 if present, else lowest bank)
    currentBank = selectInitialBank(chipSections);

    // Decide GAME/EXROM wiring using header + chip layout
    determineWiringMode();

    if (mapper)
    {
        mapper->attachBusInstance(bus);
        mapper->attachCartridgeInstance(this);

        if (mapperType == Cartridge::CartridgeType::DELA_EP64)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::DELA_EP7X8)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::DELA_EP256)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::REX_EP256)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::MAGICDESK)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::RETRO_REPLAY)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::IDE64)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::FREEZE_MACHINE)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::RGCD)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::EASYCALC)
            mapper->reset();

        if (mapperType == Cartridge::CartridgeType::MAGICDESK_16)
            mapper->reset();

        if (mapper && mapper->hasPersistence())
        {
            const std::string candidatePath = makePersistencePath(path);

            std::error_code ec;

            const bool persistenceExists = std::filesystem::exists(candidatePath, ec);

            if (ec)
                throw std::runtime_error("Unable to access cartridge persistence file: " + candidatePath + ": " + ec.message());

            if (persistenceExists)
            {
                if (!mapper->loadPersistence(candidatePath))
                    throw std::runtime_error("Unable to load cartridge persistence file: " + candidatePath);
            }

            // Enable persistence saving only after successful
            // validation or when no persistence file exists.
            persistencePath = candidatePath;
        }

        if (mapperType == Cartridge::CartridgeType::IEEE_488)
        {
            auto* ieeeMapper = static_cast<IEEE488Mapper*>(mapper.get());

            if (!ieeeMapper || !ieee488Bus)
                return false;

            if (!ieeeMapper->attachIEEE488BusInstance(ieee488Bus))
                return false;
        }

        // Load the selected bank through mapper logic
        return mapper->loadIntoMemory(currentBank);
    }

    // No mapper => use chipSections-based mapping
    return loadIntoMemory();
}

Cartridge::CartridgeType Cartridge::detectType(uint16_t type)
{
    switch (type)
    {
        case 0x00:  return CartridgeType::GENERIC;
        case 0x01:  return CartridgeType::ACTION_REPLAY;
        case 0x02:  return CartridgeType::KCS_POWER;
        case 0x03:  return CartridgeType::FINAL_CARTRIDGE_III;
        case 0x04:  return CartridgeType::SIMONS_BASIC;
        case 0x05:  return CartridgeType::OCEAN;
        case 0x06:  return CartridgeType::EXPERT;
        case 0x07:  return CartridgeType::FUN_PLAY;
        case 0x08:  return CartridgeType::SUPER_GAMES;
        case 0x09:  return CartridgeType::ATOMIC_POWER;
        case 0x0A:  return CartridgeType::EPYX_FASTLOAD;
        case 0x0B:  return CartridgeType::WESTERMANN;
        case 0x0C:  return CartridgeType::REX_UTILITY;
        case 0x0D:  return CartridgeType::FINAL_CARTRIDGE;
        case 0x0E:  return CartridgeType::MAGIC_FORMEL;
        case 0x0F:  return CartridgeType::C64_GAME_SYSTEM;
        case 0x10:  return CartridgeType::WARP_SPEED;
        case 0x11:  return CartridgeType::DINAMIC;
        case 0x12:  return CartridgeType::SUPER_ZAXXON;
        case 0x13:  return CartridgeType::MAGICDESK;
        case 0x14:  return CartridgeType::SUPER_SNAPSHOT_V5;
        case 0x15:  return CartridgeType::COMAL_80;
        case 0x16:  return CartridgeType::STRUCTURED_BASIC;
        case 0x17:  return CartridgeType::ROSS;
        case 0x18:  return CartridgeType::DELA_EP64;
        case 0x19:  return CartridgeType::DELA_EP7X8;
        case 0x1A:  return CartridgeType::DELA_EP256;
        case 0x1B:  return CartridgeType::REX_EP256;
        case 0x1C:  return CartridgeType::MIKRO_ASSEMBLER;
        case 0x1D:  return CartridgeType::FINAL_CARTRIDGE_PLUS;
        case 0x1E:  return CartridgeType::ACTION_REPLAY_4;
        case 0x1F:  return CartridgeType::STARDOS;
        case 0x20:  return CartridgeType::EASYFLASH;
        case 0x22:  return CartridgeType::CAPTURE;
        case 0x23:  return CartridgeType::ACTION_REPLAY_3;
        case 0x24:  return CartridgeType::RETRO_REPLAY;
        case 0x27:  return CartridgeType::IDE64;
        case 0x28:  return CartridgeType::SUPER_SNAPSHOT_V4;
        case 0x29:  return CartridgeType::IEEE_488;
        case 0x2A:  return CartridgeType::GAME_KILLER;
        case 0x2B:  return CartridgeType::PROPHET_64;
        case 0x2C:  return CartridgeType::EXOS;
        case 0x2D:  return CartridgeType::FREEZE_FRAME;
        case 0x2E:  return CartridgeType::FREEZE_MACHINE;
        case 0x2F:  return CartridgeType::SNAPSHOT_64;
        case 0x30:  return CartridgeType::SUPER_EXPLODE_V5;
        case 0x32:  return CartridgeType::ACTION_REPLAY_2;
        case 0x33:  return CartridgeType::MACH_5;
        case 0x34:  return CartridgeType::DIASHOW_MAKER;
        case 0x35:  return CartridgeType::PAGEFOX;
        case 0x36:  return CartridgeType::KINGSOFT;
        case 0x37:  return CartridgeType::SILVERROCK_128;
        case 0x38:  return CartridgeType::FORMEL_64;
        case 0x39:  return CartridgeType::RGCD;
        case 0x3B:  return CartridgeType::EASYCALC;
        case 0x3C:  return CartridgeType::GMOD2;
        case 0x3D:  return CartridgeType::MAX_BASIC;
        case 0x3F:  return CartridgeType::ZIPP_CODE_48;
        case 0x40:  return CartridgeType::BLACKBOX_V8;
        case 0x41:  return CartridgeType::BLACKBOX_V3;
        case 0x42:  return CartridgeType::BLACKBOX_V4;
        case 0x43:  return CartridgeType::REX_RAM_FLOPPY;
        case 0x44:  return CartridgeType::BIS_PLUS;
        case 0x45:  return CartridgeType::SD_BOX;
        case 0x46:  return CartridgeType::MULTIMAX;
        case 0x47:  return CartridgeType::BLACKBOX_V9;
        case 0x4A:  return CartridgeType::DREAN;
        case 0x4C:  return CartridgeType::TURTLE_GRAPHICE_II;
        case 0x4D:  return CartridgeType::FREEZE_FRAME_MK2;
        case 0x4E:  return CartridgeType::PARTNER_64;
        case 0x4F:  return CartridgeType::HYPER_BASIC;
        case 0x50:  return CartridgeType::UNIVERSAL_CARTRIDGE_1;
        case 0x51:  return CartridgeType::UNIVERSAL_CARTRIDGE_15;
        case 0x52:  return CartridgeType::UNIVERSAL_CARTRIDGE_2;
        case 0x53:  return CartridgeType::BMP_DATA_TURBO_2000;
        case 0x55:  return CartridgeType::MAGICDESK_16;
        case 0x56:  return CartridgeType::PROTOVISION_MEGABYTER;
        default:    return CartridgeType::UNKNOWN;
    }
}

std::string Cartridge::getMapperName() const
{
    switch (mapperType)
    {
        case CartridgeType::GENERIC:                return "Generic 8K/16K";
        case CartridgeType::ACTION_REPLAY:          return "Action Replay";
        case CartridgeType::KCS_POWER:              return "KCS Power Cartridge";
        case CartridgeType::FINAL_CARTRIDGE_III:    return "Final Cartridge III";
        case CartridgeType::SIMONS_BASIC:           return "Simon's BASIC";
        case CartridgeType::OCEAN:                  return "Ocean";
        case CartridgeType::EXPERT:                 return "Expert";
        case CartridgeType::FUN_PLAY:               return "Fun Play";
        case CartridgeType::SUPER_GAMES:            return "Super Games";
        case CartridgeType::ATOMIC_POWER:           return "Atomic Power";
        case CartridgeType::EPYX_FASTLOAD:          return "Epyx Fastload";
        case CartridgeType::WESTERMANN:             return "Westermann Learning";
        case CartridgeType::REX_UTILITY:            return "Rex Utility";
        case CartridgeType::FINAL_CARTRIDGE:        return "Final Cartridge";
        case CartridgeType::MAGIC_FORMEL:           return "Magic Formel";
        case CartridgeType::C64_GAME_SYSTEM:        return "C64 Game System, System 3";
        case CartridgeType::WARP_SPEED:             return "Warp Speed";
        case CartridgeType::DINAMIC:                return "DINAMIC";
        case CartridgeType::SUPER_ZAXXON:           return "Zaxxon, Super Zaxxon";
        case CartridgeType::MAGICDESK:              return "Magic Desk";
        case CartridgeType::SUPER_SNAPSHOT_V5:      return "Super SnapShot V5";
        case CartridgeType::COMAL_80:               return "Comal 80";
        case CartridgeType::STRUCTURED_BASIC:       return "Structured BASIC";
        case CartridgeType::ROSS:                   return "ROSS";
        case CartridgeType::DELA_EP64:              return "Dela EP64";
        case CartridgeType::DELA_EP7X8:             return "Dela EP7x8";
        case CartridgeType::DELA_EP256:             return "Dela EP256";
        case CartridgeType::REX_EP256:              return "Rex EP256";
        case CartridgeType::MIKRO_ASSEMBLER:        return "Mikro Assembler";
        case CartridgeType::FINAL_CARTRIDGE_PLUS:   return "Final Cartridge Plus";
        case CartridgeType::ACTION_REPLAY_4:        return "Action Replay 4";
        case CartridgeType::STARDOS:                return "Star DOS";
        case CartridgeType::EASYFLASH:              return "EasyFlash";
        case CartridgeType::CAPTURE:                return "Capture";
        case CartridgeType::ACTION_REPLAY_3:        return "Action Replay 3";
        case CartridgeType::RETRO_REPLAY:           return "Retro Replay (Subtype 1: Nordic Replay)";
        case CartridgeType::IDE64:                  return "IDE64";
        case CartridgeType::SUPER_SNAPSHOT_V4:      return "Super Snapshot V4";
        case CartridgeType::IEEE_488:               return "IEEE-488";
        case CartridgeType::UNUSED_XBANK:           return "Unused XBank";
        case CartridgeType::GAME_KILLER:            return "Game Killer";
        case CartridgeType::PROPHET_64:             return "Prophet 64";
        case CartridgeType::EXOS:                   return "EXOS";
        case CartridgeType::ACTION_REPLAY_2:        return "Action Replay 2";
        case CartridgeType::MACH_5:                 return "Mach 5";
        case CartridgeType::DIASHOW_MAKER:          return "Diashow Maker";
        case CartridgeType::PAGEFOX:                return "Pagefox";
        case CartridgeType::KINGSOFT:               return "Kingsoft";
        case CartridgeType::SILVERROCK_128:         return "Silverrock 128K";
        case CartridgeType::FORMEL_64:              return "Formel 64";
        case CartridgeType::RGCD:                   return "RGCD";
        case CartridgeType::EASYCALC:               return "EasyCalc";
        case CartridgeType::FREEZE_FRAME:           return "Freeze Frame";
        case CartridgeType::FREEZE_MACHINE:         return "Freeze Machine";
        case CartridgeType::SNAPSHOT_64:            return "Snapshot64";
        case CartridgeType::SUPER_EXPLODE_V5:       return "Super Explode V5";
        case CartridgeType::GMOD2:                  return "Gmod2";
        case CartridgeType::MAX_BASIC:              return "MAX BASIC";
        case CartridgeType::ZIPP_CODE_48:           return "ZIPP-CODE 48";
        case CartridgeType::BLACKBOX_V8:            return "BlackBox V8";
        case CartridgeType::BLACKBOX_V3:            return "BlackBox V3";
        case CartridgeType::BLACKBOX_V4:            return "BlackBox V4";
        case CartridgeType::REX_RAM_FLOPPY:         return "Rex RAM-Floppy";
        case CartridgeType::BIS_PLUS:               return "BIS-Plus";
        case CartridgeType::SD_BOX:                 return "SD-BOX";
        case CartridgeType::MULTIMAX:               return "MultiMAX";
        case CartridgeType::BLACKBOX_V9:            return "BlackBox V9";
        case CartridgeType::DREAN:                  return "Drean H.E.R.O.";
        case CartridgeType::TURTLE_GRAPHICE_II:     return "Turtle Graphics II";
        case CartridgeType::FREEZE_FRAME_MK2:       return "Freeze Frame MK2";
        case CartridgeType::PARTNER_64:             return "Partner 64";
        case CartridgeType::HYPER_BASIC:            return "Hyper-BASIC";
        case CartridgeType::UNIVERSAL_CARTRIDGE_1:  return "Universal Cartridge 1";
        case CartridgeType::UNIVERSAL_CARTRIDGE_15: return "Universal Cartridge 1.5";
        case CartridgeType::UNIVERSAL_CARTRIDGE_2:  return "Universal Cartridge 2";
        case CartridgeType::BMP_DATA_TURBO_2000:    return "BMP Data Turbo 2000";
        case CartridgeType::MAGICDESK_16:           return "Magic Desk 16";
        case CartridgeType::PROTOVISION_MEGABYTER:  return "Protovision Megabyter";
        case CartridgeType::UNKNOWN:                return "Unknown cartridge format";
    }
    // Default
    return "Unknown";
}

uint8_t Cartridge::read(uint16_t address)
{
    const uint64_t cycle = cpu ? cpu->getTotalCycles() : 0;

    if (!mapper)
        return dataBus ? dataBus->sample(cycle) : 0xFF;

    if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_ROM))
    {
        std::ostringstream out;

        out << "[CART:ROM] mapper read $"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << int(address)
            << " mapper="
            << getMapperName();

        traceMgr->recordCartROM(out.str(), makeCartStamp());
    }

    const bool drivesBus = mapper->readDrivesBus(address);
    const uint8_t value = mapper->read(address);

    if (drivesBus && dataBus)
        dataBus->drive(value, DataBusLatch::Driver::Cartridge, cycle);

    return value;
}

uint8_t Cartridge::readRAM(size_t offset)
{
    const uint64_t cycle = cpu ? cpu->getTotalCycles() : 0;

    if (!hasRAM || offset >= ramData.size())
        return dataBus ? dataBus->sample(cycle) : 0xFF;

    const uint8_t value = ramData[offset];

    if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_RAM))
    {
        std::ostringstream out;
        out << "[CART:RAM] read offset=$"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << int(offset)
            << " value=$"
            << std::setw(2)
            << int(value);

        traceMgr->recordCartRAM(out.str(), makeCartStamp());
    }

    if (dataBus)
       dataBus->drive(value, DataBusLatch::Driver::Cartridge, cycle);

    return value;
}

uint8_t Cartridge::peek(uint16_t address) const
{
    if (!mapper)
        return dataBus ? dataBus->sample() : 0xFF;

    return mapper->peek(address);
}

uint8_t Cartridge::peekRAM(size_t offset) const
{
    if (!hasRAM || offset >= ramData.size())
        return dataBus ? dataBus->sample() : 0xFF;

    return ramData[offset];
}

void Cartridge::write(uint16_t address, uint8_t value)
{
    if (mapper)
    {
        if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_CTRL))
        {
            std::ostringstream out;
            out << "[CART:CTRL] write $"
                << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << int(address)
                << " value=$" << std::setw(2) << int(value)
                << " mapper=" << getMapperName();
            traceMgr->recordCartControl(out.str(), makeCartStamp());
        }

        mapper->write(address, value);

        std::ostringstream oss;
        oss << "CPU write to address: $"
            << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << int(address)
            << " with value: $"
            << std::setw(2) << int(value);

        const std::string out = oss.str();
        traceActiveWindows(out.c_str());

        return;
    }
}

void Cartridge::writeRAM(size_t offset, uint8_t value)
{
    if (!hasRAM || offset >= ramData.size()) return;

    if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_RAM))
    {
        std::ostringstream out;
        out << "[CART:RAM] write offset=$"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << int(offset)
            << " value=$"
            << std::setw(2)
            << int(value);

        traceMgr->recordCartRAM(out.str(), makeCartStamp());
    }

    ramData[offset] = value;
}

uint8_t Cartridge::readCartridge(uint16_t offset, cartLocation location) const
{
    switch (location)
    {
        case cartLocation::LO:
            if (offset >= cart_lo.size())
                throw std::runtime_error("Error: Attempt to read past end of cartridge lo");
            return cart_lo[offset];

        case cartLocation::HI:
            if (offset >= cart_hi.size())
                throw std::runtime_error("Error: Attempt to read past end of cartridge hi");
            return cart_hi[offset];

        case cartLocation::HI_E000:
            if (offset >= cart_hi_e000.size())
                throw std::runtime_error("Error: Attempt to read past end of cartridge hi e000");
            return cart_hi_e000[offset];

        default:
            return 0xFF;
    }
}

void Cartridge::writeCartridge(uint16_t address, uint8_t value, cartLocation location)
{
    switch(location)
    {
        case cartLocation::LO:
        {
            if (address < cart_lo.size())
                cart_lo[address] = value;
            else
                throw std::runtime_error("Error: Attempt to write past end of cartridge lo size");
            break;
        }
        case cartLocation::HI:
        {
            if (address < cart_hi.size())
                cart_hi[address] = value;
            else
                throw std::runtime_error("Error: Attempt to write past end of cartridge hi size");
            break;
        }
        case cartLocation::HI_E000:
        {
            if (address < cart_hi_e000.size())
                cart_hi_e000[address] = value;
            else
                throw std::runtime_error("Error: Attempt to write past end of cartridge hi e000 size");
            break;
        }
        default:
            break;
    }
}

void Cartridge::setExternalKernalActive(bool enabled)
{
    if (!bus)
        return;

    bus->setExternalKernalActive(enabled);
}

bool Cartridge::setCurrentBank(uint16_t bank)
{
    bool bankFound = false;
    for (const auto &section : chipSections)
    {
        if (section.bankNumber == bank)
        {
            bankFound = true;
            break;
        }
    }
    if (!bankFound)
        return false;

    currentBank = bank;

    // Refresh memory mapping after switching banks
    if (!loadIntoMemory())
        return false;

    traceActiveWindows("Bank Switch");

    return true;
}

uint16_t Cartridge::getNumberOfBanks() const
{
    std::set<uint16_t> uniqueBanks;
    for (const auto &section : chipSections)
    {
        uniqueBanks.insert(section.bankNumber);
    }
    return static_cast<uint16_t>(uniqueBanks.size());
}

bool Cartridge::hasSectionAt(uint16_t address) const
{
    for (const auto& section : chipSections)
    {
        if (section.loadAddress == address)
        return true;
    }
    return false;
}

bool Cartridge::loadFile(const std::string& path, std::vector<uint8_t>& buffer)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);

    if (!file.is_open())
        return false;

    const std::streamsize size = file.tellg();

    if (size < 0)
        return false;

    file.seekg(0, std::ios::beg);

    if (!file)
        return false;

    buffer.resize(static_cast<size_t>(size));

    if (size > 0)
    {
        if (!file.read(
                reinterpret_cast<char*>(buffer.data()),
                size))
        {
            buffer.clear();
            return false;
        }
    }

    return true;
}

bool Cartridge::loadIntoMemory()
{
    if (mapper)
        return mapper->loadIntoMemory(currentBank);

    // Iterate through only the sections for the current bank.
    for (const auto &section : chipSections)
    {
        if (section.bankNumber != currentBank)
            continue;

        // Check for a 16K chunk and split it.
        if (section.data.size() == 16384)
        {
            // Load First 8K into LO
            {
                cartLocation location = cartLocation::LO;
                uint16_t loBase = CART_LO_START;
                // Calculate an optional offset if loadAddress isn't exactly CART_LO_START.
                uint16_t loOffset = (section.loadAddress >= loBase) ? section.loadAddress - loBase : 0;

                #ifdef Debug
                std::cout << "Loading 16K section: LO bank at address 0x" << std::hex << (loBase + loOffset) << std::endl;
                #endif // Debug

                for (size_t i = 0; i < 8192; ++i)
                    writeCartridge(loOffset + i, section.data[i], location);
            }
            // Load Second 8K into HI
            {
                cartLocation location = cartLocation::HI;

                #ifdef Debug
                // Determine HI base based on header flags.
                uint16_t hiBase = (exROMLine && !gameLine) ? CART_HI_START1 : CART_HI_START;
                std::cout << "Loading 16K section: HI bank at base address 0x" << std::hex << hiBase << std::endl;
                #endif // Debug

                // For HI, we write starting at offset 0.
                for (size_t i = 8192; i < section.data.size(); ++i)
                    writeCartridge(i - 8192, section.data[i], location);
            }
        }
        // If the section is exactly 8K, load it into the proper bank as indicated by its load address.
        else if (section.data.size() == 8192)
        {
            cartLocation location;
            uint16_t baseAddress;
            if (section.loadAddress == CART_LO_START)
            {
                location = cartLocation::LO;
                baseAddress = CART_LO_START;
            }
            else if (section.loadAddress == CART_HI_START)
            {
                location = cartLocation::HI;
                baseAddress = CART_HI_START;
            }
            else if (section.loadAddress == CART_HI_START1)
            {
                location = cartLocation::HI_E000;
                baseAddress = CART_HI_START1;
            }
            else
                continue;

            #ifdef Debug
            std::cout << "Loading 8K section into " << ((location == cartLocation::LO) ? "LO" : "HI")
                      << " bank, starting at base 0x" << std::hex << baseAddress << std::endl;
            #endif // Debug

            for (size_t i = 0; i < section.data.size(); i++)
            {
                uint16_t offset = (section.loadAddress - baseAddress) + i;
                writeCartridge(offset, section.data[i], location);
            }

        }
        else
        {
            #ifdef Debug
            std::cout << "Loading non-standard section of size " << section.data.size()
                      << " at CPU address 0x" << std::hex << section.loadAddress << std::endl;
            #endif // Debug

            for (size_t i = 0; i < section.data.size(); ++i)
            {
                const uint16_t cpuAddr = static_cast<uint16_t>(section.loadAddress + i);

                cartLocation loc{};
                uint16_t cartOff = 0;

                if (!mapCpuAddrToCartOffset(cpuAddr, wiringMode, loc, cartOff))
                    continue; // outside cart windows

                if (cartOff >= 8192)
                    continue;

                writeCartridge(cartOff, section.data[i], loc);
            }
        }
    }
    return true;
}

void Cartridge::clearCartridge(cartLocation location)
{
    const uint16_t area_size = 8192; // 8KB

    // Iterate through all offsets in the 8KB block and write 0xFF
    for (uint16_t offset = 0; offset < area_size; ++offset)
        writeCartridge(offset, 0xFF, location);
}

CartridgeWriteRoute Cartridge::cpuWriteRoute(uint16_t address) const
{
    if (!mapper)
        return CartridgeWriteRoute::System;

    return mapper->cpuWriteRoute(address);
}

bool Cartridge::processChipSections()
{
    size_t offset = sizeof(header); // 64 Byte header

    // Loop through until we run out of sections to process
    while (offset < romData.size())
    {
        if (offset + sizeof(crtChipHeader) > romData.size())
            return false;

        // Read from the current offset
        crtChipHeader chipHdr;
        std::memcpy(&chipHdr, romData.data() + offset, sizeof(chipHdr));

        // Convert multi-byte fields from big-endian to host endianness.
        chipHdr.packetLength = swap32(chipHdr.packetLength);
        chipHdr.chipType     = swap16(chipHdr.chipType);
        chipHdr.bankNumber   = swap16(chipHdr.bankNumber);
        chipHdr.loadAddress  = swap16(chipHdr.loadAddress);
        chipHdr.romSize      = swap16(chipHdr.romSize);

        if (std::strncmp(chipHdr.signature, "CHIP", 4) != 0)
            return false;

        // Move past the CHIP header
        offset += sizeof(chipHdr);

        // Decide payload length:
        // Prefer romSize, but if packetLength looks sane and fits the file, trust it.
        uint32_t payloadLen = chipHdr.romSize;

        if (chipHdr.packetLength >= sizeof(crtChipHeader))
        {
            const uint32_t pktPayload = chipHdr.packetLength - static_cast<uint32_t>(sizeof(crtChipHeader));

            // Trust pktPayload only if it fits within the remaining file and is non-zero.
            // (Some CRTs lie about packetLength; don't fail just because of mismatch.)
            if (pktPayload > 0 && (offset + pktPayload) <= romData.size())
            {
                payloadLen = pktPayload;
            }
        }

        // Validate payload fits in file
        if (offset + payloadLen > romData.size())
            return false;

        // Store the current bank of chip data
        chipSection section;
        section.chipType    = chipHdr.chipType;
        section.bankNumber  = chipHdr.bankNumber;
        section.loadAddress = chipHdr.loadAddress;
        section.data.resize(payloadLen);

        std::memcpy(section.data.data(), romData.data() + offset, payloadLen);

        switch (chipHdr.chipType)
        {
            case 0: // ROM CHIP
            default:
            {
                chipSections.push_back(section);
                cartSize += payloadLen;   // accumulate total ROM size
                break;
            }

            case 1: // RAM CHIP
            {
                // Update RamData to size of CHIP and copy data in
                hasRAM = true;
                ramData = section.data;
                break;
            }
        }

        // Update the offset to the next CHIP section
        offset += payloadLen;
    }

    return true;
}

void Cartridge::determineWiringMode()
{
    // Default
    wiringMode = WiringMode::NONE;
    setExROMLine(true);
    setGameLine(true);

    if (mapperType == CartridgeType::FUN_PLAY)
    {
        wiringMode = WiringMode::CART_8K;
        setExROMLine(false);
        setGameLine(true);
        return;
    }

    bool any8000 = false, anyA000 = false, any16K = false;

    for (const auto& s : chipSections)
    {
        const uint32_t start = s.loadAddress;
        const uint32_t end   = s.loadAddress + static_cast<uint32_t>(s.data.size()); // exclusive

        if (s.loadAddress == 0x8000 && s.data.size() >= 16384) any16K = true;
        if (start <= 0x9FFF && end > 0x8000)  any8000 = true;
        if (start <= 0xBFFF && end > 0xA000)  anyA000 = true;
    }

    // 1) Prefer the CRT header wiring first (most authoritative)
    // header.exROMLine / header.gameLine are file-provided line levels (0/1).
    if (header.exROMLine && !header.gameLine)
    {
        wiringMode = WiringMode::CART_ULTIMAX;
        setExROMLine(true);
        setGameLine(false);
        return;
    }
    if (!header.exROMLine && !header.gameLine)
    {
        wiringMode = WiringMode::CART_16K;
        setExROMLine(false);
        setGameLine(false);
        return;
    }
    if (!header.exROMLine && header.gameLine)
    {
        wiringMode = WiringMode::CART_8K;
        setExROMLine(false);
        setGameLine(true);
        return;
    }

    // 2) If header was inconclusive (NONE), then infer from chip windows.
    //    IMPORTANT: do NOT treat anyE000 as Ultimax by itself.
    if (mapperType == CartridgeType::OCEAN)
    {
        if (anyA000 || any16K)
        {
            wiringMode = WiringMode::CART_16K;
            setExROMLine(false);
            setGameLine(false);
        }
        else if (any8000)
        {
            wiringMode = WiringMode::CART_8K;
            setExROMLine(false);
            setGameLine(true);
        }
        return;
    }

    // Generic inference (no Ultimax inference from E000)
    if (anyA000 || any16K)
    {
        wiringMode = WiringMode::CART_16K;
        setExROMLine(false);
        setGameLine(false);
    }
    else if (any8000)
    {
        wiringMode = WiringMode::CART_8K;
        setExROMLine(false);
        setGameLine(true);
    }
    else
    {
        wiringMode = WiringMode::NONE;
        setExROMLine(true);
        setGameLine(true);
    }
}

void Cartridge::traceActiveWindows(const char* why)
{
    if (!traceMgr || !traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_BANK))
        return;

    auto stamp = traceMgr->makeStamp(cpu ? cpu->getTotalCycles() : 0, vic ? vic->getCurrentRaster() : 0,
        vic ? vic->getRasterDot() : 0);

    const std::string mapperName = getMapperName();

    switch (wiringMode)
    {
        case WiringMode::CART_8K:
            traceMgr->recordCartBank(mapperName.c_str(), currentBank, 0x8000, 0x9FFF, stamp);
            break;

        case WiringMode::CART_16K:
            traceMgr->recordCartBank(mapperName.c_str(), currentBank, 0x8000, 0xBFFF, stamp);
            break;

        case WiringMode::CART_ULTIMAX:
            traceMgr->recordCartBank(mapperName.c_str(), currentBank, 0x8000, 0x9FFF, stamp);
            traceMgr->recordCartBank(mapperName.c_str(), currentBank, 0xE000, 0xFFFF, stamp);
            break;

        default:
            traceMgr->recordCustomEvent(std::string("CART map change (") + why + "): " + getMapperName());
            break;
    }
}

uint16_t Cartridge::selectInitialBank(const std::vector<Cartridge::chipSection>& sections)
{
    if (sections.empty())
        return 0;

    bool has0 = false;
    uint16_t minBank = 0xFFFF;

    for (const auto& s : sections)
    {
        if (s.bankNumber == 0)
            has0 = true;

        if (s.bankNumber < minBank)
            minBank = s.bankNumber;
    }

    return has0 ? 0 : minBank;
}

bool Cartridge::mapCpuAddrToCartOffset(uint16_t cpuAddr, Cartridge::WiringMode requestedMode,
                                       cartLocation& outLoc, uint16_t& outOffset)
{
    // $8000-$9FFF always maps to cart LO when a cart is active
    if (cpuAddr >= 0x8000 && cpuAddr <= 0x9FFF)
    {
        outLoc = cartLocation::LO;
        outOffset = static_cast<uint16_t>(cpuAddr - 0x8000);
        return true;
    }

    // $A000-$BFFF only maps to cart HI in 16K mode
    if (requestedMode == Cartridge::WiringMode::CART_16K)
    {
        if (cpuAddr >= 0xA000 && cpuAddr <= 0xBFFF)
        {
            outLoc = cartLocation::HI;
            outOffset = static_cast<uint16_t>(cpuAddr - 0xA000);
            return true;
        }
    }

    // Ultimax high ROM at $E000-$FFFF
    if (requestedMode == Cartridge::WiringMode::CART_ULTIMAX && cpuAddr >= 0xE000)
    {
        outLoc = cartLocation::HI_E000;
        outOffset = static_cast<uint16_t>(cpuAddr - 0xE000);
        return true;
    }

    return false;
}

std::unique_ptr<CartridgeMapper> Cartridge::createMapper(CartridgeType t)
{
    switch (t)
    {
        case CartridgeType::GENERIC:                return std::make_unique<GenericMapper>();
        case CartridgeType::ACTION_REPLAY:          return std::make_unique<ActionReplayMapper>();
        case CartridgeType::KCS_POWER:              return std::make_unique<KCSPowerMapper>();
        case CartridgeType::FINAL_CARTRIDGE_III:    return std::make_unique<FinalCartridgeIIIMapper>();
        case CartridgeType::SIMONS_BASIC:           return std::make_unique<SimonsBasicMapper>();
        case CartridgeType::OCEAN:                  return std::make_unique<OceanMapper>();
        case CartridgeType::EXPERT:                 return std::make_unique<ExpertMapper>();
        case CartridgeType::FUN_PLAY:               return std::make_unique<FunPlayMapper>();
        case CartridgeType::SUPER_GAMES:            return std::make_unique<SuperGamesMapper>();
        case CartridgeType::ATOMIC_POWER:           return std::make_unique<AtomicPowerMapper>();
        case CartridgeType::EPYX_FASTLOAD:          return std::make_unique<EpyxFastloadMapper>();
        case CartridgeType::WESTERMANN:             return std::make_unique<WestermannMapper>();
        case CartridgeType::REX_UTILITY:            return std::make_unique<RexUtilityMapper>();
        case CartridgeType::FINAL_CARTRIDGE:        return std::make_unique<FinalCartridgeMapper>();
        case CartridgeType::MAGIC_FORMEL:           return std::make_unique<MagicFormelMapper>();
        case CartridgeType::C64_GAME_SYSTEM:        return std::make_unique<C64GameSystemMapper>();
        case CartridgeType::WARP_SPEED:             return std::make_unique<WarpSpeedMapper>();
        case CartridgeType::DINAMIC:                return std::make_unique<DinamicMapper>();
        case CartridgeType::SUPER_ZAXXON:           return std::make_unique<SuperZaxxonMapper>();
        case CartridgeType::MAGICDESK:              return std::make_unique<MagicDeskMapper>();
        case CartridgeType::SUPER_SNAPSHOT_V5:      return std::make_unique<SuperSnapshotV5Mapper>();
        case CartridgeType::COMAL_80:               return std::make_unique<Comal80Mapper>();
        case CartridgeType::STRUCTURED_BASIC:       return std::make_unique<StructuredBasicMapper>();
        case CartridgeType::ROSS:                   return std::make_unique<RossMapper>();
        case CartridgeType::DELA_EP64:              return std::make_unique<DelaEP64Mapper>();
        case CartridgeType::DELA_EP7X8:             return std::make_unique<DelaEP7x8Mapper>();
        case CartridgeType::DELA_EP256:             return std::make_unique<DelaEP256Mapper>();
        case CartridgeType::REX_EP256:              return std::make_unique<RexEP256Mapper>();
        case CartridgeType::MIKRO_ASSEMBLER:        return std::make_unique<MikroAssemblerMapper>();
        case CartridgeType::FINAL_CARTRIDGE_PLUS:   return std::make_unique<FinalCartridgePlusMapper>();
        case CartridgeType::ACTION_REPLAY_4:        return std::make_unique<ActionReplay4Mapper>();
        case CartridgeType::STARDOS:                return std::make_unique<StarDOSMapper>();
        case CartridgeType::EASYFLASH:              return std::make_unique<EasyFlashMapper>();
        case CartridgeType::CAPTURE:                return std::make_unique<CaptureMapper>();
        case CartridgeType::ACTION_REPLAY_3:        return std::make_unique<ActionReplay3Mapper>();
        case CartridgeType::RETRO_REPLAY:           return std::make_unique<RetroReplayMapper>();
        case CartridgeType::IDE64:                  return std::make_unique<IDE64Mapper>();
        case CartridgeType::SUPER_SNAPSHOT_V4:      return std::make_unique<SuperSnapshotV4Mapper>();
        case CartridgeType::IEEE_488:               return std::make_unique<IEEE488Mapper>();
        case CartridgeType::GAME_KILLER:            return std::make_unique<GameKillerMapper>();
        case CartridgeType::PROPHET_64:             return std::make_unique<Prophet64Mapper>();
        case CartridgeType::EXOS:                   return std::make_unique<EXOSMapper>();
        case CartridgeType::FREEZE_FRAME:           return std::make_unique<FreezeFrameMapper>();
        case CartridgeType::FREEZE_MACHINE:         return std::make_unique<FreezeMachineMapper>();
        case CartridgeType::SNAPSHOT_64:            return std::make_unique<Snapshot64Mapper>();
        case CartridgeType::SUPER_EXPLODE_V5:       return std::make_unique<SuperExplodeV5Mapper>();
        case CartridgeType::ACTION_REPLAY_2:        return std::make_unique<ActionReplay2Mapper>();
        case CartridgeType::MACH_5:                 return std::make_unique<Mach5Mapper>();
        case CartridgeType::DIASHOW_MAKER:          return std::make_unique<DiashowMakerMapper>();
        case CartridgeType::PAGEFOX:                return std::make_unique<PagefoxMapper>();
        case CartridgeType::KINGSOFT:               return std::make_unique<KingsoftMapper>();
        case CartridgeType::SILVERROCK_128:         return std::make_unique<Silverrock128Mapper>();
        case CartridgeType::FORMEL_64:              return std::make_unique<Formel64Mapper>();
        case CartridgeType::RGCD:                   return std::make_unique<RGCDMapper>();
        case CartridgeType::EASYCALC:               return std::make_unique<EasyCalcMapper>();
        case CartridgeType::GMOD2:                  return std::make_unique<GMod2Mapper>();
        case CartridgeType::MAX_BASIC:              return std::make_unique<MAXBASICMapper>();
        case CartridgeType::ZIPP_CODE_48:           return std::make_unique<ZippCode48Mapper>();
        case CartridgeType::BLACKBOX_V8:            return std::make_unique<BlackBoxV8Mapper>();
        case CartridgeType::BLACKBOX_V3:            return std::make_unique<BlackBoxV3Mapper>();
        case CartridgeType::BLACKBOX_V4:            return std::make_unique<BlackBoxV4Mapper>();
        case CartridgeType::REX_RAM_FLOPPY:         return std::make_unique<RexRAMFloppyMapper>();
        case CartridgeType::BIS_PLUS:               return std::make_unique<BISPlusMapper>();
        case CartridgeType::SD_BOX:                 return std::make_unique<SDBoxMapper>();
        case CartridgeType::MULTIMAX:               return std::make_unique<MultiMAXMapper>();
        case CartridgeType::BLACKBOX_V9:            return std::make_unique<BlackBoxV9Mapper>();
        case CartridgeType::DREAN:                  return std::make_unique<DreanMapper>();
        case CartridgeType::TURTLE_GRAPHICE_II:     return std::make_unique<TurtleGraphicsIIMapper>();
        case CartridgeType::FREEZE_FRAME_MK2:       return std::make_unique<FreezeFrameMK2Mapper>();
        case CartridgeType::PARTNER_64:             return std::make_unique<Partner64Mapper>();
        case CartridgeType::HYPER_BASIC:            return std::make_unique<HyperBasicMapper>();
        case CartridgeType::UNIVERSAL_CARTRIDGE_1:  return std::make_unique<UniversalCartridge1Mapper>();
        case CartridgeType::UNIVERSAL_CARTRIDGE_15: return std::make_unique<UniversalCartridge15Mapper>();
        case CartridgeType::UNIVERSAL_CARTRIDGE_2:  return std::make_unique<UniversalCartridge2Mapper>();
        case CartridgeType::BMP_DATA_TURBO_2000:    return std::make_unique<BMPDataTurbo2000Mapper>();
        case CartridgeType::MAGICDESK_16:           return std::make_unique<MagicDesk16Mapper>();
        case CartridgeType::PROTOVISION_MEGABYTER:  return std::make_unique<ProtovisionMegabyterMapper>();

        default:
            return nullptr; // UNKNOWN => treat as “no mapper”, use chipSections mapping
    }
}

void Cartridge::configureRAM(size_t sizeBytes)
{
    hasRAM = (sizeBytes > 0);
    ramData.assign(sizeBytes, 0x00);
}

void Cartridge::clearRAM()
{
    hasRAM = false;
    ramData.clear();
}

std::string Cartridge::makePersistencePath(const std::string& romPath) const
{
    std::filesystem::path p(romPath);
    p.replace_extension(".cartpersist");
    return p.string();
}

void Cartridge::saveCurrentPersistence()
{
    namespace fs = std::filesystem;

    if (!mapper || !mapper->hasPersistence() || persistencePath.empty())
        return;

    const fs::path destination(persistencePath);

    fs::path tempDirectory = destination;
    tempDirectory += ".saving";

    const fs::path tempPath = tempDirectory / "cartridge.tmp";

    std::error_code ec;

    if (!fs::create_directory(tempDirectory, ec) || ec)
    {
        std::cerr
            << "[Cartridge] Unable to reserve persistence "
            << "temporary directory: "
            << tempDirectory << '\n';

        return;
    }

    auto cleanup = [&]()
    {
        std::error_code cleanupError;

        fs::remove(tempPath, cleanupError);

        cleanupError.clear();
        fs::remove(tempDirectory, cleanupError);
    };

    try
    {
        if (!mapper->savePersistence(tempPath.string()))
        {
            std::cerr
                << "[Cartridge] Unable to save persistence: "
                << persistencePath << '\n';

            cleanup();
            return;
        }

        ec.clear();
        fs::rename(tempPath, destination, ec);

        if (ec)
        {
            std::cerr
                << "[Cartridge] Unable to replace persistence: "
                << persistencePath << ": "
                << ec.message() << '\n';

            cleanup();
            return;
        }

        cleanup();
    }
    catch (...)
    {
        cleanup();

        std::cerr
            << "[Cartridge] Unexpected persistence save failure: "
            << persistencePath << '\n';
    }
}

void Cartridge::setExROMLine(bool level)
{
    if (exROMLine == level)
        return;

    exROMLine = level;

    if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_LINE))
    {
        auto stamp = traceMgr->makeStamp(
            cpu ? cpu->getTotalCycles() : 0,
            vic ? vic->getCurrentRaster() : 0,
            vic ? vic->getRasterDot() : 0);

        std::ostringstream out;
        out << "[CART:LINE] EXROM=" << (exROMLine ? "1" : "0")
            << " mapper=" << getMapperName();
        traceMgr->recordCartLine(out.str(), stamp);
    }
}

void Cartridge::setGameLine(bool level)
{
    if (gameLine == level)
        return;

    gameLine = level;

    if (traceMgr && traceMgr->cartDetailOn(TraceManager::TraceDetail::CART_LINE))
    {
        auto stamp = traceMgr->makeStamp(
            cpu ? cpu->getTotalCycles() : 0,
            vic ? vic->getCurrentRaster() : 0,
            vic ? vic->getRasterDot() : 0);

        std::ostringstream out;
        out << "[CART:LINE] GAME=" << (gameLine ? "1" : "0")
            << " mapper=" << getMapperName();
        traceMgr->recordCartLine(out.str(), stamp);
    }
}

uint8_t Cartridge::sampleDataBus() const
{
    return dataBus ? dataBus->sample() : 0xFF;
}

std::string Cartridge::getGameName() const
{
    size_t len = 0;

    while (len < sizeof(header.gameName) && header.gameName[len] != '\0')
        ++len;

    return std::string(header.gameName, len);
}

TraceManager::Stamp Cartridge::makeCartStamp() const
{
     if (!traceMgr)
        return { 0, 0, 0 };

    return traceMgr->makeStamp(
        cpu ? cpu->getTotalCycles() : 0,
        vic ? vic->getCurrentRaster() : 0,
        vic ? vic->getRasterDot() : 0);
}
