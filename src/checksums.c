#include "checksums.h"

#include <stddef.h>
#include <stdint.h>

#define COUNT(array) (sizeof(array) / sizeof(*(array)))

int jenkins_hash(const char* key) {
    uint32_t hash = 0;
    for (; *key; key++) {
        hash += (uint32_t)(signed char)*key;
        hash += hash << 10;
        hash ^= (uint32_t)((int32_t)hash >> 6);
    }
    hash += hash << 3;
    hash ^= (uint32_t)((int32_t)hash >> 11);
    hash += hash << 15;
    return (int)hash;
}

// Precomputed GSC opcode checksums of the unmodified scripts: a row per map, a column per
// gametype, both found by the jenkins_hash of their name. Names were recovered by hashing
// known map and gametype names; every entry resolved.
// A map without a row fails the build. A gametype without its column does not: the
// later columns shift and the last one is zero.
// clang-format off
static const int mapHashesSp[] = {
    (int)0x50E4D67A, // zombie_theater
    (int)0x07C2B3D3, // zombie_pentagon
    (int)0x09D292AA, // zombietron
    (int)0xD738D6FB, // zombie_cod5_prototype
    (int)0x97D91C04, // zombie_cod5_asylum
    (int)0xCC12CF54, // zombie_cod5_sumpf
    (int)0x715D1555, // zombie_cod5_factory
    (int)0x215F6F98, // zombie_cosmodrome
    (int)0x5CC5210D, // zombie_coast
    (int)0x6399D364, // zombie_temple
    (int)0x50DA358D, // zombie_moon
};

static const int gametypeHashesSp[] = {
    (int)0x67EA3F3C, // zom
};

static const ChecksumEntry checksumsSp[][COUNT(gametypeHashesSp)] = {
    { { 0x07112B77, 0x000AEC07 } }, // zombie_theater
    { { 0x4189326F, 0x000B8D53 } }, // zombie_pentagon
    { { 0xD11281E6, 0x00085DEF } }, // zombietron
    { { 0xF58FD825, 0x000AB933 } }, // zombie_cod5_prototype
    { { 0xCD1F5B37, 0x000AB32E } }, // zombie_cod5_asylum
    { { 0xC63D19EF, 0x000AF39A } }, // zombie_cod5_sumpf
    { { 0x1DF0415F, 0x000ADEC2 } }, // zombie_cod5_factory
    { { 0xFB80507B, 0x000B6C9E } }, // zombie_cosmodrome
    { { 0x9E79CE21, 0x000BD166 } }, // zombie_coast
    { { 0xD37A5899, 0x000D46BF } }, // zombie_temple
    { { 0xA5AB275F, 0x000C77D2 } }, // zombie_moon
};
typedef char ChecksumsSpRowCheck[COUNT(checksumsSp) == COUNT(mapHashesSp) ? 1 : -1];

static const int mapHashesMp[] = {
    (int)0x15DCDABF, // mp_array
    (int)0x8C8EB7F9, // mp_cracked
    (int)0xA75B5EC6, // mp_crisis
    (int)0x63B3AC1F, // mp_firingrange
    (int)0x162DE73C, // mp_duga
    (int)0x331F89FC, // mp_hanoi
    (int)0xC4D2ED63, // mp_cairo
    (int)0x97A999D5, // mp_havoc
    (int)0x9164BC40, // mp_cosmodrome
    (int)0xFACAEC27, // mp_nuked
    (int)0x34504D14, // mp_radiation
    (int)0x1DC2EE8B, // mp_mountain
    (int)0xC12CA53C, // mp_villa
    (int)0x18F695FE, // mp_russianbase
    (int)0xC7796344, // mp_berlinwall2
    (int)0x12EDAFE8, // mp_discovery
    (int)0x99443F20, // mp_kowloon
    (int)0xA874DF3D, // mp_stadium
    (int)0xC1E098E0, // mp_gridlock
    (int)0x6979D00F, // mp_hotel
    (int)0x61430EDD, // mp_outskirts
    (int)0x0444CB52, // mp_zoo
    (int)0x427094CA, // mp_drivein
    (int)0x5F684D19, // mp_area51
    (int)0xECC6B487, // mp_golfcourse
    (int)0xEA52B87A, // mp_silo
};

static const int gametypeHashesMp[] = {
    (int)0xA79BB2BD, // tdm
    (int)0xDD6F4A20, // dm
    (int)0x1148A15E, // sd
    (int)0x9912D511, // dom
    (int)0x487AF09E, // koth
    (int)0xBA5C3457, // dem
    (int)0xFB399121, // ctf
    (int)0xA26E4A60, // sab
    (int)0xEB51AAE5, // gun
    (int)0x72613F6D, // hlnd
    (int)0xCD71DB69, // oic
    (int)0x7901E0EE, // shrp
};

static const ChecksumEntry checksumsMp[][COUNT(gametypeHashesMp)] = {
    { // mp_array
        { 0x3005DF05, 0x0007E725 }, // tdm
        { 0x3E48D832, 0x0007E5F1 }, // dm
        { 0xCB3D9BE4, 0x0007FF8D }, // sd
        { 0x4DC241B9, 0x000805DD }, // dom
        { 0xBA9F141F, 0x0007FFBD }, // koth
        { 0xE345993E, 0x000804ED }, // dem
        { 0xB389E6E7, 0x000809FD }, // ctf
        { 0x220F26B3, 0x0007FD41 }, // sab
        { 0x20FCC30B, 0x0007EAC1 }, // gun
        { 0xB19409C6, 0x0007E8CD }, // hlnd
        { 0x3ADBE825, 0x0007EAA5 }, // oic
        { 0x153ACDB0, 0x0007F0F1 }, // shrp
    },
    { // mp_cracked
        { 0x5707BCF1, 0x0007E2CE }, // tdm
        { 0xB8E4441E, 0x0007E19A }, // dm
        { 0x224033D0, 0x0007FB36 }, // sd
        { 0x6D1E57A5, 0x00080186 }, // dom
        { 0x5AC48E0B, 0x0007FB66 }, // koth
        { 0xE73D4D2A, 0x00080096 }, // dem
        { 0xA5E410D3, 0x000805A6 }, // ctf
        { 0x5D1E189F, 0x0007F8EA }, // sab
        { 0xE381C4F7, 0x0007E66A }, // gun
        { 0x9D52EDB2, 0x0007E476 }, // hlnd
        { 0x52248611, 0x0007E64E }, // oic
        { 0x759E2D9C, 0x0007EC9A }, // shrp
    },
    { // mp_crisis
        { 0xC489B2BF, 0x0007B83D }, // tdm
        { 0x23C4262C, 0x0007B709 }, // dm
        { 0x5BA8FC5E, 0x0007D0A5 }, // sd
        { 0x0D2D7E73, 0x0007D6F5 }, // dom
        { 0xA230CC59, 0x0007D0D5 }, // koth
        { 0x2E5BAE38, 0x0007D605 }, // dem
        { 0x3738E921, 0x0007DB15 }, // ctf
        { 0x3E5ADFED, 0x0007CE59 }, // sab
        { 0xEA755A45, 0x0007BBD9 }, // gun
        { 0xD7A618C0, 0x0007B9E5 }, // hlnd
        { 0xD62E63DF, 0x0007BBBD }, // oic
        { 0xEA25652A, 0x0007C209 }, // shrp
    },
    { // mp_firingrange
        { 0x0790C3B1, 0x00079F78 }, // tdm
        { 0x23B5285E, 0x00079E44 }, // dm
        { 0x3F0F8710, 0x0007B7E0 }, // sd
        { 0x62FFD465, 0x0007BE30 }, // dom
        { 0xE9D6EFCB, 0x0007B810 }, // koth
        { 0x1A02DB6A, 0x0007BD40 }, // dem
        { 0xFB1E2E93, 0x0007C250 }, // ctf
        { 0x9398805F, 0x0007B594 }, // sab
        { 0x7D7160B7, 0x0007A314 }, // gun
        { 0x8FB857F2, 0x0007A120 }, // hlnd
        { 0x53657CD1, 0x0007A2F8 }, // oic
        { 0x98FCCADC, 0x0007A944 }, // shrp
    },
    { // mp_duga
        { 0x78E076D4, 0x0007F259 }, // tdm
        { 0x9094C8C7, 0x0007F125 }, // dm
        { 0xFDB33A55, 0x00080AC1 }, // sd
        { 0x3C7A00A0, 0x00081111 }, // dom
        { 0x3835CFFA, 0x00080AF1 }, // koth
        { 0x11B9B33B, 0x00081021 }, // dem
        { 0xA85E5232, 0x00081531 }, // ctf
        { 0xE45435E6, 0x00080875 }, // sab
        { 0x85E3188E, 0x0007F5F5 }, // gun
        { 0x23006FB3, 0x0007F401 }, // hlnd
        { 0xB0F881B4, 0x0007F5D9 }, // oic
        { 0x28CE6C09, 0x0007FC25 }, // shrp
    },
    { // mp_hanoi
        { 0x25270207, 0x0007ED68 }, // tdm
        { 0xDB3083BA, 0x0007EC34 }, // dm
        { 0x579466C8, 0x000805D0 }, // sd
        { 0x78E7CAD3, 0x00080C20 }, // dom
        { 0xC5D94AAD, 0x00080600 }, // koth
        { 0x20CF7F2E, 0x00080B30 }, // dem
        { 0x248292E5, 0x00081040 }, // ctf
        { 0x0FFA1799, 0x00080384 }, // sab
        { 0x56BE4C41, 0x0007F104 }, // gun
        { 0x026FD1A6, 0x0007EF10 }, // hlnd
        { 0x7744A4E7, 0x0007F0E8 }, // oic
        { 0xC852B97C, 0x0007F734 }, // shrp
    },
    { // mp_cairo
        { 0xD0C37436, 0x0007D123 }, // tdm
        { 0x854B59E9, 0x0007CFEF }, // dm
        { 0xF757E4F7, 0x0007E98B }, // sd
        { 0xBB95CD02, 0x0007EFDB }, // dom
        { 0x473184DC, 0x0007E9BB }, // koth
        { 0x248BC55D, 0x0007EEEB }, // dem
        { 0x794D6D14, 0x0007F3FB }, // ctf
        { 0x7E5561C8, 0x0007E73F }, // sab
        { 0x2BC17670, 0x0007D4BF }, // gun
        { 0xF599B7D5, 0x0007D2CB }, // hlnd
        { 0xF2C39716, 0x0007D4A3 }, // oic
        { 0x574EA7AB, 0x0007DAEF }, // shrp
    },
    { // mp_havoc
        { 0x6D240475, 0x0007B430 }, // tdm
        { 0x9F8C91E2, 0x0007B2FC }, // dm
        { 0x1B224C14, 0x0007CC98 }, // sd
        { 0xBDFC3829, 0x0007D2E8 }, // dom
        { 0x0F3CD20F, 0x0007CCC8 }, // koth
        { 0x368731EE, 0x0007D1F8 }, // dem
        { 0x3D907ED7, 0x0007D708 }, // ctf
        { 0x3EA30DA3, 0x0007CA4C }, // sab
        { 0x33E837FB, 0x0007B7CC }, // gun
        { 0x3228AC76, 0x0007B5D8 }, // hlnd
        { 0xC3F2F595, 0x0007B7B0 }, // oic
        { 0x6CF34CE0, 0x0007BDFC }, // shrp
    },
    { // mp_cosmodrome
        { 0x3CC86166, 0x0007F65C }, // tdm
        { 0x372AA213, 0x0007F528 }, // dm
        { 0x98E2D8C5, 0x00080EC4 }, // sd
        { 0x6996E21A, 0x00081514 }, // dom
        { 0x5D3B4580, 0x00080EF4 }, // koth
        { 0x7315E51F, 0x00081424 }, // dem
        { 0x9029E448, 0x00081934 }, // ctf
        { 0x43C2C614, 0x00080C78 }, // sab
        { 0xE341C66C, 0x0007F9F8 }, // gun
        { 0x16A7C1A7, 0x0007F804 }, // hlnd
        { 0x52A29A86, 0x0007F9DC }, // oic
        { 0x8EC6AC91, 0x00080028 }, // shrp
    },
    { // mp_nuked
        { 0xB2EA9189, 0x0007985B }, // tdm
        { 0x0EBDF9B6, 0x00079727 }, // dm
        { 0x85166368, 0x0007B0C3 }, // sd
        { 0x6952B03D, 0x0007B713 }, // dom
        { 0x5AA2E4A3, 0x0007B0F3 }, // koth
        { 0x07383EC2, 0x0007B623 }, // dem
        { 0x84884F6B, 0x0007BB33 }, // ctf
        { 0xCC1D5337, 0x0007AE77 }, // sab
        { 0xE486B78F, 0x00079BF7 }, // gun
        { 0x2CE8874A, 0x00079A03 }, // hlnd
        { 0x84D4FAA9, 0x00079BDB }, // oic
        { 0x2A895934, 0x0007A227 }, // shrp
    },
    { // mp_radiation
        { 0x451857AD, 0x00080111 }, // tdm
        { 0xD1BF28DA, 0x0007FFDD }, // dm
        { 0x9DB6DC8C, 0x00081979 }, // sd
        { 0xA3F41A61, 0x00081FC9 }, // dom
        { 0x56933CC7, 0x000819A9 }, // koth
        { 0x72EE89E6, 0x00081ED9 }, // dem
        { 0xA669CF8F, 0x000823E9 }, // ctf
        { 0x185BAF5B, 0x0008172D }, // sab
        { 0xE3EC8BB3, 0x000804AD }, // gun
        { 0x242ABA6E, 0x000802B9 }, // hlnd
        { 0x312D60CD, 0x00080491 }, // oic
        { 0xDC10AE58, 0x00080ADD }, // shrp
    },
    { // mp_mountain
        { 0x9063C2EE, 0x0007C1A9 }, // tdm
        { 0x9EC645E1, 0x0007C075 }, // dm
        { 0x2421516F, 0x0007DA11 }, // sd
        { 0x220C10BA, 0x0007E061 }, // dom
        { 0xF32F3E14, 0x0007DA41 }, // koth
        { 0xD6EB2C55, 0x0007DF71 }, // dem
        { 0x655E284C, 0x0007E481 }, // ctf
        { 0x7E59C800, 0x0007D7C5 }, // sab
        { 0x57EFE2A8, 0x0007C545 }, // gun
        { 0x564910CD, 0x0007C351 }, // hlnd
        { 0xAB2B6DCE, 0x0007C529 }, // oic
        { 0x121C3F23, 0x0007CB75 }, // shrp
    },
    { // mp_villa
        { 0xEBA41CD3, 0x0007B351 }, // tdm
        { 0x8CAB7246, 0x0007B21D }, // dm
        { 0xE9EFEED4, 0x0007CBB9 }, // sd
        { 0xC8C6B49F, 0x0007D209 }, // dom
        { 0x72B39CF9, 0x0007CBE9 }, // koth
        { 0xF46CEEBA, 0x0007D119 }, // dem
        { 0x201A4B31, 0x0007D629 }, // ctf
        { 0x8E9AE0E5, 0x0007C96D }, // sab
        { 0x1C9A478D, 0x0007B6ED }, // gun
        { 0x454E7732, 0x0007B4F9 }, // hlnd
        { 0xD451D7B3, 0x0007B6D1 }, // oic
        { 0x0C00D288, 0x0007BD1D }, // shrp
    },
    { // mp_russianbase
        { 0x77644968, 0x0007D779 }, // tdm
        { 0x436D2695, 0x0007D645 }, // dm
        { 0xC97D9247, 0x0007EFE1 }, // sd
        { 0xBE503C1C, 0x0007F631 }, // dom
        { 0xF1684682, 0x0007F011 }, // koth
        { 0xB08D57A1, 0x0007F541 }, // dem
        { 0xC191B94A, 0x0007FA51 }, // ctf
        { 0xDD496916, 0x0007ED95 }, // sab
        { 0xD442E56E, 0x0007DB15 }, // gun
        { 0xB1B56829, 0x0007D921 }, // hlnd
        { 0x564CD288, 0x0007DAF9 }, // oic
        { 0x69553413, 0x0007E145 }, // shrp
    },
    { // mp_berlinwall2
        { 0xC585FA74, 0x0007EE35 }, // tdm
        { 0xF275CEE1, 0x0007ED01 }, // dm
        { 0x74401F13, 0x0008069D }, // sd
        { 0xAC754A28, 0x00080CED }, // dom
        { 0xB605960E, 0x000806CD }, // koth
        { 0x491492ED, 0x00080BFD }, // dem
        { 0x1F779AD6, 0x0008110D }, // ctf
        { 0x7E3A8DA2, 0x00080451 }, // sab
        { 0x4F46BFFA, 0x0007F1D1 }, // gun
        { 0x647DA575, 0x0007EFDD }, // hlnd
        { 0x53884B94, 0x0007F1B5 }, // oic
        { 0x251783DF, 0x0007F801 }, // shrp
    },
    { // mp_discovery
        { 0xBCE10E82, 0x0007F78B }, // tdm
        { 0xC10ECBEF, 0x0007F657 }, // dm
        { 0xE2596621, 0x00080FF3 }, // sd
        { 0xDCEE0236, 0x00081643 }, // dom
        { 0x88583C1C, 0x00081023 }, // koth
        { 0x6898ABFB, 0x00081553 }, // dem
        { 0xB13F68E4, 0x00081A63 }, // ctf
        { 0x14F537B0, 0x00080DA7 }, // sab
        { 0x07B4E208, 0x0007FB27 }, // gun
        { 0x46F1A683, 0x0007F933 }, // hlnd
        { 0xE21DFFA2, 0x0007FB0B }, // oic
        { 0x07ADA6ED, 0x00080157 }, // shrp
    },
    { // mp_kowloon
        { 0xE38B2911, 0x00083EEF }, // tdm
        { 0xFE640F04, 0x00083DBB }, // dm
        { 0x9B5A0892, 0x00085757 }, // sd
        { 0x4EEF02DD, 0x00085DA7 }, // dom
        { 0x157CAA37, 0x00085787 }, // koth
        { 0x1AF5A978, 0x00085CB7 }, // dem
        { 0x79934C6F, 0x000861C7 }, // ctf
        { 0x9CB8E023, 0x0008550B }, // sab
        { 0xC82222CB, 0x0008428B }, // gun
        { 0xF90985F0, 0x00084097 }, // hlnd
        { 0x0793B3F1, 0x0008426F }, // oic
        { 0xAE2CEA46, 0x000848BB }, // shrp
    },
    { // mp_stadium
        { 0x8BBBAAD9, 0x0007C551 }, // tdm
        { 0x4008B5CC, 0x0007C41D }, // dm
        { 0x1432915A, 0x0007DDB9 }, // sd
        { 0xD5BE18A5, 0x0007E409 }, // dom
        { 0x22EA35FF, 0x0007DDE9 }, // koth
        { 0x7D097C40, 0x0007E319 }, // dem
        { 0x8CF46037, 0x0007E829 }, // ctf
        { 0x5EB9DFEB, 0x0007DB6D }, // sab
        { 0x4381BA93, 0x0007C8ED }, // gun
        { 0x7B88A0B8, 0x0007C6F9 }, // hlnd
        { 0x20A055B9, 0x0007C8D1 }, // oic
        { 0x13C75F0E, 0x0007CF1D }, // shrp
    },
    { // mp_gridlock
        { 0xA725F766, 0x0007F02A }, // tdm
        { 0x0A4A5893, 0x0007EEF6 }, // dm
        { 0x58CCAC45, 0x00080892 }, // sd
        { 0xAC57FA1A, 0x00080EE2 }, // dom
        { 0xBF97FC80, 0x000808C2 }, // koth
        { 0x52EF799F, 0x00080DF2 }, // dem
        { 0x5CD90F48, 0x00081302 }, // ctf
        { 0x1CFCAF14, 0x00080646 }, // sab
        { 0x520D0B6C, 0x0007F3C6 }, // gun
        { 0xD4822A27, 0x0007F1D2 }, // hlnd
        { 0xA9450086, 0x0007F3AA }, // oic
        { 0x23F83E11, 0x0007F9F6 }, // shrp
    },
    { // mp_hotel
        { 0x529A90A9, 0x000826A3 }, // tdm
        { 0xC329615C, 0x0008256F }, // dm
        { 0x2C3BAA6A, 0x00083F0B }, // sd
        { 0xFA1A9575, 0x0008455B }, // dom
        { 0x5A5DB74F, 0x00083F3B }, // koth
        { 0xD99A60D0, 0x0008446B }, // dem
        { 0x30AC9787, 0x0008497B }, // ctf
        { 0x8910603B, 0x00083CBF }, // sab
        { 0x7AD15CE3, 0x00082A3F }, // gun
        { 0x076F8B48, 0x0008284B }, // hlnd
        { 0x65B89389, 0x00082A23 }, // oic
        { 0x6F0C411E, 0x0008306F }, // shrp
    },
    { // mp_outskirts
        { 0xAF86F6E3, 0x00081AB1 }, // tdm
        { 0xBD180B10, 0x0008197D }, // dm
        { 0x593B6CC2, 0x00083319 }, // sd
        { 0x8B2DC597, 0x00083969 }, // dom
        { 0x8357A1FD, 0x00083349 }, // koth
        { 0xED4CA01C, 0x00083879 }, // dem
        { 0x8CD8ECC5, 0x00083D89 }, // ctf
        { 0xB8554091, 0x000830CD }, // sab
        { 0xB68244E9, 0x00081E4D }, // gun
        { 0xE669C8A4, 0x00081C59 }, // hlnd
        { 0x2D28E003, 0x00081E31 }, // oic
        { 0x548DB28E, 0x0008247D }, // shrp
    },
    { // mp_zoo
        { 0xE1E90FFB, 0x0007D9E9 }, // tdm
        { 0x8F8BC42E, 0x0007D8B5 }, // dm
        { 0xF846D83C, 0x0007F251 }, // sd
        { 0x8135A2C7, 0x0007F8A1 }, // dom
        { 0x9DF01DA1, 0x0007F281 }, // koth
        { 0xF7BDD5A2, 0x0007F7B1 }, // dem
        { 0x190829D9, 0x0007FCC1 }, // ctf
        { 0x4AA3248D, 0x0007F005 }, // sab
        { 0x8CF5A535, 0x0007DD85 }, // gun
        { 0xA3E0CC1A, 0x0007DB91 }, // hlnd
        { 0x2B08C2DB, 0x0007DD69 }, // oic
        { 0xF379A0F0, 0x0007E3B5 }, // shrp
    },
    { // mp_drivein
        { 0x0C5E69C8, 0x0007F96A }, // tdm
        { 0x532D193B, 0x0007F836 }, // dm
        { 0x7BBAF9C9, 0x000811D2 }, // sd
        { 0xCF9A6994, 0x00081822 }, // dom
        { 0x8E421DEE, 0x00081202 }, // koth
        { 0xF8DCADAF, 0x00081732 }, // dem
        { 0x7C565C26, 0x00081C42 }, // ctf
        { 0xDE8289DA, 0x00080F86 }, // sab
        { 0xCCD2A082, 0x0007FD06 }, // gun
        { 0xCD674627, 0x0007FB12 }, // hlnd
        { 0x7B3E64A8, 0x0007FCEA }, // oic
        { 0x835B757D, 0x00080336 }, // shrp
    },
    { // mp_area51
        { 0x4C0F1D5C, 0x00082334 }, // tdm
        { 0xE209814F, 0x00082200 }, // dm
        { 0xB85B06DD, 0x00083B9C }, // sd
        { 0xAA8CEF28, 0x000841EC }, // dom
        { 0x4BD81A82, 0x00083BCC }, // koth
        { 0xBA8BA3C3, 0x000840FC }, // dem
        { 0x80B4ECBA, 0x0008460C }, // ctf
        { 0x0A07886E, 0x00083950 }, // sab
        { 0xD55B5B16, 0x000826D0 }, // gun
        { 0x722C303B, 0x000824DC }, // hlnd
        { 0x0344683C, 0x000826B4 }, // oic
        { 0x1266F091, 0x00082D00 }, // shrp
    },
    { // mp_golfcourse
        { 0x87FC8839, 0x0007B40C }, // tdm
        { 0xC123E066, 0x0007B2D8 }, // dm
        { 0x46A8AA18, 0x0007CC74 }, // sd
        { 0x185466ED, 0x0007D2C4 }, // dom
        { 0x4500BB53, 0x0007CCA4 }, // koth
        { 0x5E026572, 0x0007D1D4 }, // dem
        { 0xA657A61B, 0x0007D6E4 }, // ctf
        { 0xE234E9E7, 0x0007CA28 }, // sab
        { 0xADB2CE3F, 0x0007B7A8 }, // gun
        { 0x97582DFA, 0x0007B5B4 }, // hlnd
        { 0xE84CF159, 0x0007B78C }, // oic
        { 0x38C3DFE4, 0x0007BDD8 }, // shrp
    },
    { // mp_silo
        { 0x81DBBBF5, 0x0007DA08 }, // tdm
        { 0x689B9728, 0x0007D8D4 }, // dm
        { 0x86D00136, 0x0007F270 }, // sd
        { 0xAED6EAC1, 0x0007F8C0 }, // dom
        { 0x573D579B, 0x0007F2A0 }, // koth
        { 0xD4024C9C, 0x0007F7D0 }, // dem
        { 0xD806BBD3, 0x0007FCE0 }, // ctf
        { 0xCB2A9A87, 0x0007F024 }, // sab
        { 0xBA7D232F, 0x0007DDA4 }, // gun
        { 0xFD67DB14, 0x0007DBB0 }, // hlnd
        { 0x41BACED5, 0x0007DD88 }, // oic
        { 0x61A1ADEA, 0x0007E3D4 }, // shrp
    },
};
typedef char ChecksumsMpRowCheck[COUNT(checksumsMp) == COUNT(mapHashesMp) ? 1 : -1];
// clang-format on

/** Index of name's hash in hashes, -1 if it is not in there. */
static int hash_index(const int* hashes, int count, const char* name) {
    int hash = jenkins_hash(name);
    for (int i = 0; i < count; i++) {
        if (hashes[i] == hash) {
            return i;
        }
    }
    return -1;
}

#define HASH_INDEX(hashes, name) hash_index(hashes, COUNT(hashes), name)

const ChecksumEntry* checksum_lookup(bool multiplayer, const char* mapname,
                                     const char* gametype) {
    int map =
        multiplayer ? HASH_INDEX(mapHashesMp, mapname) : HASH_INDEX(mapHashesSp, mapname);
    int mode = multiplayer ? HASH_INDEX(gametypeHashesMp, gametype)
                           : HASH_INDEX(gametypeHashesSp, gametype);
    if (map < 0 || mode < 0) {
        return NULL;
    }
    return multiplayer ? &checksumsMp[map][mode] : &checksumsSp[map][mode];
}
