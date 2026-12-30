#include "World/GrandCastleLayout.h"

namespace GrandCastleLayout
{
	namespace Internal
	{
		struct FCellMeta
		{
			int32 Floor, GX, GY, Quarter;
			ERoomKind Kind;
			const TCHAR* Name;
		};

		// Floors 1-5 (36 rooms each = full 4/4 on every storey) = 180 enclosed halls (81,920 m²) + open-air Rooftop (16,384 m²)!
		static const FCellMeta CellTable[] = {
			// ==================== FLOOR 1 (0..35) ====================
			// --- Floor 1 Part 1: Southwest Quarter (gx 0..2, gy 0..2) ---
			{ 0, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW BASTION")           }, // 0
			{ 0, 0, 1, 1, ERoomKind::Gatehouse,      TEXT("SOUTH ENTRY VESTIBULE")}, // 1  (PLAYER SPAWN)
			{ 0, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW GRAND STAIRWELL")   }, // 2  (OPEN TO FLOOR 2!)
			{ 0, 1, 0, 1, ERoomKind::Cloister,       TEXT("WEST CLOISTER")        }, // 3
			{ 0, 1, 1, 1, ERoomKind::GreatHall,      TEXT("THE GREAT HALL")       }, // 4
			{ 0, 1, 2, 1, ERoomKind::BanquetHall,    TEXT("SOUTH BANQUET HALL")   }, // 5
			{ 0, 2, 0, 1, ERoomKind::Armory,         TEXT("NW ARMORY")            }, // 6
			{ 0, 2, 1, 1, ERoomKind::Colonnade,      TEXT("WEST GRAND COLONNADE") }, // 7
			{ 0, 2, 2, 1, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SW")   }, // 8

			// --- Floor 1 Part 2: Northwest Quarter (gx 3..5, gy 0..2) ---
			{ 0, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("WEST FORGE & VAULT")   }, // 9
			{ 0, 3, 1, 2, ERoomKind::GreatHall,      TEXT("ROYAL CATHEDRAL NAVE") }, // 10
			{ 0, 3, 2, 2, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NW")   }, // 11
			{ 0, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("GRAND ROYAL LIBRARY")  }, // 12
			{ 0, 4, 1, 2, ERoomKind::ThroneHall,     TEXT("GRAND THRONE HALL")    }, // 13
			{ 0, 4, 2, 2, ERoomKind::Chapel,         TEXT("VAULTED CHAPEL")       }, // 14
			{ 0, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW BASTION")           }, // 15
			{ 0, 5, 1, 2, ERoomKind::Gatehouse,      TEXT("NORTH GATEHOUSE")      }, // 16
			{ 0, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW GRAND STAIRWELL")   }, // 17 (OPEN TO FLOOR 2!)

			// --- Floor 1 Part 3: Southeast Quarter (gx 0..2, gy 3..5) ---
			{ 0, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE GRAND STAIRWELL")   }, // 18 (OPEN TO FLOOR 2!)
			{ 0, 0, 4, 3, ERoomKind::Gatehouse,      TEXT("SE GATEHOUSE")         }, // 19
			{ 0, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE BASTION")           }, // 20
			{ 0, 1, 3, 3, ERoomKind::GrandKitchen,   TEXT("GRAND KITCHEN HALL")   }, // 21
			{ 0, 1, 4, 3, ERoomKind::GreatHall,      TEXT("KNIGHTS TOURNEY HALL") }, // 22
			{ 0, 1, 5, 3, ERoomKind::Cloister,       TEXT("EAST CLOISTER")        }, // 23
			{ 0, 2, 3, 3, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SE")   }, // 24
			{ 0, 2, 4, 3, ERoomKind::Colonnade,      TEXT("EAST GRAND COLONNADE") }, // 25
			{ 0, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("ROYAL TREASURY VAULT") }, // 26

			// --- Floor 1 Part 4: Northeast Quarter (gx 3..5, gy 3..5) ---
			{ 0, 3, 3, 4, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NE")   }, // 27
			{ 0, 3, 4, 4, ERoomKind::GreatHall,      TEXT("WAR COUNCIL NAVE")     }, // 28
			{ 0, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("EAST ALCHEMY FORGE")   }, // 29
			{ 0, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("ROYAL TAPESTRY HALL")  }, // 30
			{ 0, 4, 4, 4, ERoomKind::ImperialHall,   TEXT("IMPERIAL BALLROOM")    }, // 31
			{ 0, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("EAST ROYAL ARCHIVES")  }, // 32
			{ 0, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE GRAND STAIRWELL")   }, // 33 (OPEN TO FLOOR 2!)
			{ 0, 5, 4, 4, ERoomKind::Gatehouse,      TEXT("NE GATEHOUSE")         }, // 34
			{ 0, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE BASTION")           }, // 35

			// ==================== FLOOR 2 (36..71) ====================
			// --- Floor 2 Part 1: Southwest Quarter (gx 0..2, gy 0..2) ---
			{ 1, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW UPPER BASTION")       }, // 36
			{ 1, 0, 1, 1, ERoomKind::Colonnade,      TEXT("SOUTH BARBICAN GALLERY") }, // 37
			{ 1, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW UPPER STAIRWELL")     }, // 38 (OPEN WELL + FLOOR 3 GATE)
			{ 1, 1, 0, 1, ERoomKind::Cloister,       TEXT("WEST UPPER CLOISTER")    }, // 39
			{ 1, 1, 1, 1, ERoomKind::GreatHall,      TEXT("ROYAL AUDIENCE HALL")    }, // 40
			{ 1, 1, 2, 1, ERoomKind::BanquetHall,    TEXT("LORDS DINING GALLERY")   }, // 41
			{ 1, 2, 0, 1, ERoomKind::RoyalLibrary,   TEXT("SCHOLARS SCRIPTORIUM")   }, // 42
			{ 1, 2, 1, 1, ERoomKind::Colonnade,      TEXT("UPPER GRAND COLONNADE")  }, // 43
			{ 1, 2, 2, 1, ERoomKind::Rotunda,        TEXT("UPPER ROTUNDA SW")       }, // 44

			// --- Floor 2 Part 2: Northwest Quarter (gx 3..5, gy 0..2) ---
			{ 1, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("UPPER ALCHEMY CHAMBER")  }, // 45
			{ 1, 3, 1, 2, ERoomKind::GreatHall,      TEXT("HIGH CATHEDRAL GALLERY") }, // 46
			{ 1, 3, 2, 2, ERoomKind::Rotunda,        TEXT("UPPER ROTUNDA NW")       }, // 47
			{ 1, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("GRAND ARCHIVE GALLERY")  }, // 48
			{ 1, 4, 1, 2, ERoomKind::ThroneHall,     TEXT("HIGH ROYAL COUNCIL")     }, // 49
			{ 1, 4, 2, 2, ERoomKind::Chapel,         TEXT("UPPER ROYAL CHAPEL")     }, // 50
			{ 1, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW UPPER BASTION")       }, // 51
			{ 1, 5, 1, 2, ERoomKind::Colonnade,      TEXT("NORTH BARBICAN GALLERY") }, // 52
			{ 1, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW UPPER STAIRWELL")     }, // 53 (OPEN WELL + FLOOR 3 GATE)

			// --- Floor 2 Part 3: Southeast Quarter (gx 0..2, gy 3..5) ---
			{ 1, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE UPPER STAIRWELL")     }, // 54 (OPEN WELL + FLOOR 3 GATE)
			{ 1, 0, 4, 3, ERoomKind::Colonnade,      TEXT("SE BARBICAN GALLERY")    }, // 55
			{ 1, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE UPPER BASTION")       }, // 56
			{ 1, 1, 3, 3, ERoomKind::BanquetHall,    TEXT("ROYAL FEASTING HALL")    }, // 57
			{ 1, 1, 4, 3, ERoomKind::GreatHall,      TEXT("UPPER TOURNEY GALLERY")  }, // 58
			{ 1, 1, 5, 3, ERoomKind::Cloister,       TEXT("EAST UPPER CLOISTER")    }, // 59
			{ 1, 2, 3, 3, ERoomKind::Rotunda,        TEXT("UPPER ROTUNDA SE")       }, // 60
			{ 1, 2, 4, 3, ERoomKind::Colonnade,      TEXT("EAST UPPER COLONNADE")   }, // 61
			{ 1, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("CROWN TREASURY HALL")    }, // 62

			// --- Floor 2 Part 4: Northeast Quarter (gx 3..5, gy 3..5) ---
			{ 1, 3, 3, 4, ERoomKind::Rotunda,        TEXT("UPPER ROTUNDA NE")       }, // 63
			{ 1, 3, 4, 4, ERoomKind::GreatHall,      TEXT("HIGH WAR COUNCIL HALL")  }, // 64
			{ 1, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("EAST ALCHEMY SANCTUM")   }, // 65
			{ 1, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("ROYAL TAPESTRY GALLERY") }, // 66
			{ 1, 4, 4, 4, ERoomKind::ImperialHall,   TEXT("GRAND IMPERIAL BALLROOM")}, // 67
			{ 1, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("ROYAL CODEX ARCHIVES")   }, // 68
			{ 1, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE UPPER STAIRWELL")     }, // 69 (OPEN WELL + FLOOR 3 GATE)
			{ 1, 5, 4, 4, ERoomKind::Colonnade,      TEXT("NE BARBICAN GALLERY")    }, // 70
			{ 1, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE UPPER BASTION")       }, // 71

			// ==================== FLOOR 3 — PART 1: SW QUARTER (72..80) ====================
			{ 2, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW CROWN BASTION")       }, // 72
			{ 2, 0, 1, 1, ERoomKind::Colonnade,      TEXT("HIGH SOUTH GALLERY")     }, // 73
			{ 2, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW SPIRE STAIRWELL")     }, // 74 (OPEN WELL + FLOOR 4 GATE)
			{ 2, 1, 0, 1, ERoomKind::Cloister,       TEXT("HIGH WEST CLOISTER")     }, // 75
			{ 2, 1, 1, 1, ERoomKind::ImperialHall,   TEXT("HIGH SOVEREIGN HALL")    }, // 76
			{ 2, 1, 2, 1, ERoomKind::Chapel,         TEXT("SKYLINE CHAPEL")         }, // 77
			{ 2, 2, 0, 1, ERoomKind::RoyalLibrary,   TEXT("GRAND STAR ARCHIVES")    }, // 78
			{ 2, 2, 1, 1, ERoomKind::TreasuryVault,  TEXT("HIGH ROYAL TREASURY")    }, // 79
			{ 2, 2, 2, 1, ERoomKind::Rotunda,        TEXT("CROWN ROTUNDA SW")       }, // 80

			// ==================== FLOOR 3 — PART 2: NW QUARTER (81..89) ====================
			{ 2, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("CROWN ALCHEMY VAULT")    }, // 81
			{ 2, 3, 1, 2, ERoomKind::GreatHall,      TEXT("CROWN CATHEDRAL NAVE")   }, // 82
			{ 2, 3, 2, 2, ERoomKind::Rotunda,        TEXT("CROWN ROTUNDA NW")       }, // 83
			{ 2, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("IMPERIAL STAR LIBRARY")  }, // 84
			{ 2, 4, 1, 2, ERoomKind::ThroneHall,     TEXT("HIGH IMPERIAL THRONE")   }, // 85
			{ 2, 4, 2, 2, ERoomKind::BanquetHall,    TEXT("HIGH COUNCIL FEAST HALL")}, // 86
			{ 2, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW CROWN BASTION")       }, // 87
			{ 2, 5, 1, 2, ERoomKind::Colonnade,      TEXT("HIGH NORTH GALLERY")     }, // 88
			{ 2, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW SPIRE STAIRWELL")     }, // 89 (OPEN WELL + FLOOR 4 GATE)

			// ==================== FLOOR 3 — PART 3: SE QUARTER (90..98) ====================
			{ 2, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE SPIRE STAIRWELL")     }, // 90 (OPEN WELL + FLOOR 4 GATE)
			{ 2, 0, 4, 3, ERoomKind::Colonnade,      TEXT("HIGH SE GALLERY")        }, // 91
			{ 2, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE CROWN BASTION")       }, // 92
			{ 2, 1, 3, 3, ERoomKind::BanquetHall,    TEXT("SOLAR BANQUET HALL")     }, // 93
			{ 2, 1, 4, 3, ERoomKind::GreatHall,      TEXT("GRAND HERALDIC HALL")    }, // 94
			{ 2, 1, 5, 3, ERoomKind::Cloister,       TEXT("HIGH EAST CLOISTER")     }, // 95
			{ 2, 2, 3, 3, ERoomKind::Rotunda,        TEXT("CROWN ROTUNDA SE")       }, // 96
			{ 2, 2, 4, 3, ERoomKind::Colonnade,      TEXT("HIGH EAST COLONNADE")    }, // 97
			{ 2, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("SOVEREIGN CROWN VAULT")  }, // 98

			// ==================== FLOOR 3 — PART 4: NE QUARTER (99..107) ====================
			{ 2, 3, 3, 4, ERoomKind::Rotunda,        TEXT("CROWN ROTUNDA NE")       }, // 99
			{ 2, 3, 4, 4, ERoomKind::GreatHall,      TEXT("HIGH STRATEGY HALL")     }, // 100
			{ 2, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("HIGH ALCHEMY SANCTUM")   }, // 101
			{ 2, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("CROWN TAPESTRY HALL")    }, // 102
			{ 2, 4, 4, 4, ERoomKind::ImperialHall,   TEXT("CELESTIAL BALLROOM")     }, // 103
			{ 2, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("ASTRAL CODEX ARCHIVES")  }, // 104
			{ 2, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE SPIRE STAIRWELL")     }, // 105 (OPEN WELL + FLOOR 4 GATE)
			{ 2, 5, 4, 4, ERoomKind::Colonnade,      TEXT("HIGH NE GALLERY")        }, // 106
			{ 2, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE CROWN BASTION")       }, // 107

			// ==================== FLOOR 4 — PART 1: SW QUARTER (108..116) ====================
			{ 3, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW ZENITH BASTION")      }, // 108
			{ 3, 0, 1, 1, ERoomKind::Colonnade,      TEXT("ZENITH SOUTH GALLERY")   }, // 109
			{ 3, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW ZENITH STAIRWELL")    }, // 110 (OPEN WELL + FLOOR 5 GATE)
			{ 3, 1, 0, 1, ERoomKind::Cloister,       TEXT("ZENITH WEST CLOISTER")   }, // 111
			{ 3, 1, 1, 1, ERoomKind::ThroneHall,     TEXT("HIGH CITADEL THRONE")    }, // 112
			{ 3, 1, 2, 1, ERoomKind::BanquetHall,    TEXT("ZENITH BANQUET HALL")    }, // 113
			{ 3, 2, 0, 1, ERoomKind::RoyalLibrary,   TEXT("CITADEL STAR ARCHIVES")  }, // 114
			{ 3, 2, 1, 1, ERoomKind::Colonnade,      TEXT("ZENITH GRAND COLONNADE") }, // 115
			{ 3, 2, 2, 1, ERoomKind::Rotunda,        TEXT("ZENITH ROTUNDA SW")      }, // 116

			// ==================== FLOOR 4 — PART 2: NW QUARTER (117..125) ====================
			{ 3, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("ZENITH ALCHEMY CHAMBER") }, // 117
			{ 3, 3, 1, 2, ERoomKind::GreatHall,      TEXT("ZENITH CATHEDRAL NAVE")  }, // 118
			{ 3, 3, 2, 2, ERoomKind::Rotunda,        TEXT("ZENITH ROTUNDA NW")      }, // 119
			{ 3, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("ASTRAL ROYAL LIBRARY")   }, // 120
			{ 3, 4, 1, 2, ERoomKind::ImperialHall,   TEXT("ZENITH IMPERIAL HALL")   }, // 121
			{ 3, 4, 2, 2, ERoomKind::Chapel,         TEXT("ZENITH SKY CHAPEL")      }, // 122
			{ 3, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW ZENITH BASTION")      }, // 123
			{ 3, 5, 1, 2, ERoomKind::Colonnade,      TEXT("ZENITH NORTH GALLERY")   }, // 124
			{ 3, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW ZENITH STAIRWELL")    }, // 125 (OPEN WELL + FLOOR 5 GATE)

			// ==================== FLOOR 4 — PART 3: SE QUARTER (126..134) ====================
			{ 3, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE ZENITH STAIRWELL")    }, // 126 (OPEN WELL + FLOOR 5 GATE)
			{ 3, 0, 4, 3, ERoomKind::Colonnade,      TEXT("ZENITH SE GALLERY")      }, // 127
			{ 3, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE ZENITH BASTION")      }, // 128
			{ 3, 1, 3, 3, ERoomKind::BanquetHall,    TEXT("ASTRAL FEASTING HALL")   }, // 129
			{ 3, 1, 4, 3, ERoomKind::GreatHall,      TEXT("ZENITH TOURNEY HALL")    }, // 130
			{ 3, 1, 5, 3, ERoomKind::Cloister,       TEXT("ZENITH EAST CLOISTER")   }, // 131
			{ 3, 2, 3, 3, ERoomKind::Rotunda,        TEXT("ZENITH ROTUNDA SE")      }, // 132
			{ 3, 2, 4, 3, ERoomKind::Colonnade,      TEXT("ZENITH EAST COLONNADE")  }, // 133
			{ 3, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("ZENITH CROWN TREASURY")  }, // 134

			// ==================== FLOOR 4 — PART 4: NE QUARTER (135..143) ====================
			{ 3, 3, 3, 4, ERoomKind::Rotunda,        TEXT("ZENITH ROTUNDA NE")      }, // 135
			{ 3, 3, 4, 4, ERoomKind::GreatHall,      TEXT("ZENITH COUNCIL NAVE")    }, // 136
			{ 3, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("ZENITH EAST SANCTUM")    }, // 137
			{ 3, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("ZENITH TAPESTRY HALL")   }, // 138
			{ 3, 4, 4, 4, ERoomKind::ThroneHall,     TEXT("SOVEREIGN SKY THRONE")   }, // 139
			{ 3, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("ZENITH CODEX ARCHIVES")  }, // 140
			{ 3, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE ZENITH STAIRWELL")    }, // 141 (OPEN WELL + FLOOR 5 OPEN!)
			{ 3, 5, 4, 4, ERoomKind::Colonnade,      TEXT("ZENITH NE GALLERY")      }, // 142
			{ 3, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE ZENITH BASTION")      }, // 143

			// ==================== FLOOR 5 (FINAL INTERIOR FLOOR) — PART 1: SW QUARTER (144..152) ====================
			{ 4, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW APEX BASTION")        }, // 144
			{ 4, 0, 1, 1, ERoomKind::Colonnade,      TEXT("APEX SOUTH GALLERY")     }, // 145
			{ 4, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW ROOF STAIRWELL")      }, // 146 (OPEN TO ROOFTOP!)
			{ 4, 1, 0, 1, ERoomKind::Cloister,       TEXT("APEX WEST CLOISTER")     }, // 147
			{ 4, 1, 1, 1, ERoomKind::ImperialHall,   TEXT("APEX IMPERIAL HALL")     }, // 148
			{ 4, 1, 2, 1, ERoomKind::Chapel,         TEXT("APEX SKY CHAPEL")        }, // 149
			{ 4, 2, 0, 1, ERoomKind::RoyalLibrary,   TEXT("APEX STAR ARCHIVES")     }, // 150
			{ 4, 2, 1, 1, ERoomKind::Colonnade,      TEXT("APEX GRAND COLONNADE")   }, // 151
			{ 4, 2, 2, 1, ERoomKind::Rotunda,        TEXT("APEX ROTUNDA SW")        }, // 152

			// ==================== FLOOR 5 — PART 2: NW QUARTER (153..161) ====================
			{ 4, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("APEX ALCHEMY CHAMBER")   }, // 153
			{ 4, 3, 1, 2, ERoomKind::GreatHall,      TEXT("APEX CATHEDRAL NAVE")    }, // 154
			{ 4, 3, 2, 2, ERoomKind::Rotunda,        TEXT("APEX ROTUNDA NW")        }, // 155
			{ 4, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("SOVEREIGN SKY LIBRARY")  }, // 156
			{ 4, 4, 1, 2, ERoomKind::ThroneHall,     TEXT("APEX SOVEREIGN THRONE")  }, // 157
			{ 4, 4, 2, 2, ERoomKind::BanquetHall,    TEXT("APEX COUNCIL FEAST HALL")}, // 158
			{ 4, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW APEX BASTION")        }, // 159
			{ 4, 5, 1, 2, ERoomKind::Colonnade,      TEXT("APEX NORTH GALLERY")     }, // 160
			{ 4, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW ROOF STAIRWELL")      }, // 161 (OPEN TO ROOFTOP!)

			// ==================== FLOOR 5 — PART 3: SE QUARTER (162..170) ====================
			{ 4, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE ROOF STAIRWELL")      }, // 162 (OPEN TO ROOFTOP!)
			{ 4, 0, 4, 3, ERoomKind::Colonnade,      TEXT("APEX SE GALLERY")        }, // 163
			{ 4, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE APEX BASTION")        }, // 164
			{ 4, 1, 3, 3, ERoomKind::BanquetHall,    TEXT("SUMMIT BANQUET HALL")    }, // 165
			{ 4, 1, 4, 3, ERoomKind::GreatHall,      TEXT("APEX TOURNEY HALL")      }, // 166
			{ 4, 1, 5, 3, ERoomKind::Cloister,       TEXT("APEX EAST CLOISTER")     }, // 167
			{ 4, 2, 3, 3, ERoomKind::Rotunda,        TEXT("APEX ROTUNDA SE")        }, // 168
			{ 4, 2, 4, 3, ERoomKind::Colonnade,      TEXT("APEX EAST COLONNADE")    }, // 169
			{ 4, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("APEX CROWN TREASURY")    }, // 170

			// ==================== FLOOR 5 — PART 4: NE QUARTER (171..179) ====================
			{ 4, 3, 3, 4, ERoomKind::Rotunda,        TEXT("APEX ROTUNDA NE")        }, // 171
			{ 4, 3, 4, 4, ERoomKind::GreatHall,      TEXT("APEX COUNCIL NAVE")      }, // 172
			{ 4, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("APEX EAST SANCTUM")      }, // 173
			{ 4, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("APEX TAPESTRY HALL")     }, // 174
			{ 4, 4, 4, 4, ERoomKind::ImperialHall,   TEXT("CROWN SKY BALLROOM")     }, // 175
			{ 4, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("APEX CODEX ARCHIVES")    }, // 176
			{ 4, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE ROOF STAIRWELL")      }, // 177 (OPEN TO ROOFTOP!)
			{ 4, 5, 4, 4, ERoomKind::Colonnade,      TEXT("APEX NE GALLERY")        }, // 178
			{ 4, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE APEX BASTION")        }, // 179
		};

		bool IsTwinPortalHall(ERoomKind K)
		{
			return K == ERoomKind::GreatHall || K == ERoomKind::ThroneHall || K == ERoomKind::ImperialHall;
		}
	}

	const TArray<FRoomSpec>& Rooms()
	{
		static const TArray<FRoomSpec> List = []()
		{
			TArray<FRoomSpec> Out;
			int32 Id = 0;
			for (const Internal::FCellMeta& M : Internal::CellTable)
			{
				FRoomSpec R;
				R.Id = Id++;
				R.Floor = M.Floor;
				R.GX = M.GX;
				R.GY = M.GY;
				R.Quarter = M.Quarter;
				R.Kind = M.Kind;
				R.Name = M.Name;
				R.X0 = BandMin[M.GX];
				R.X1 = BandMax[M.GX];
				R.Y0 = BandMin[M.GY];
				R.Y1 = BandMax[M.GY];
				Out.Add(R);
			}
			return Out;
		}();
		return List;
	}

	const FRoomSpec& Room(int32 RoomId)
	{
		const TArray<FRoomSpec>& All = Rooms();
		return All[FMath::Clamp(RoomId, 0, All.Num() - 1)];
	}

	int32 RoomIdAtCell(int32 GX, int32 GY, int32 Floor)
	{
		if (!HasCell(GX, GY, Floor))
		{
			return INDEX_NONE;
		}
		static const TArray<int32> Lookup = []()
		{
			TArray<int32> Grid;
			Grid.Init(INDEX_NONE, NumFloors * GridN * GridN);
			for (const FRoomSpec& R : Rooms())
			{
				Grid[(R.Floor * GridN + R.GX) * GridN + R.GY] = R.Id;
			}
			return Grid;
		}();
		return Lookup[(Floor * GridN + GX) * GridN + GY];
	}

	const TArray<FDoorway>& Doorways()
	{
		static const TArray<FDoorway> List = []()
		{
			TArray<FDoorway> Out;
			for (int32 F = 0; F < NumFloors; ++F)
			{
				// 1. North-South passages piercing East-West partition walls (between GX and GX+1)
				for (int32 GX = 0; GX < GridN - 1; ++GX)
				{
					for (int32 GY = 0; GY < GridN; ++GY)
					{
						const int32 A = RoomIdAtCell(GX, GY, F);
						const int32 B = RoomIdAtCell(GX + 1, GY, F);
						if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
						const FRoomSpec& RA = Room(A);
						const FRoomSpec& RB = Room(B);
						const float W0 = WallMinBetween(GX), W1 = WallMaxBetween(GX);
						const float MidY = (RA.Y0 + RA.Y1) * 0.5f;
						const bool bGrand = (GY == 1 || GY == 4 || (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda));
						const float HalfW = bGrand ? 3.0f : 2.3f;
						const float H = bGrand ? 5.2f : 4.6f;
						Out.Add({ false, W0, W1, MidY - HalfW, MidY + HalfW, H, A, B, bGrand, F });
					}
				}
				// 2. East-West passages piercing North-South partition walls (between GY and GY+1)
				for (int32 GX = 0; GX < GridN; ++GX)
				{
					for (int32 GY = 0; GY < GridN - 1; ++GY)
					{
						const int32 A = RoomIdAtCell(GX, GY, F);
						const int32 B = RoomIdAtCell(GX, GY + 1, F);
						if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
						const FRoomSpec& RA = Room(A);
						const FRoomSpec& RB = Room(B);
						const float W0 = WallMinBetween(GY), W1 = WallMaxBetween(GY);
						const float MidX = (RA.X0 + RA.X1) * 0.5f;
						const bool bTwinPortals = Internal::IsTwinPortalHall(RA.Kind) || Internal::IsTwinPortalHall(RB.Kind);
						if (bTwinPortals)
						{
							Out.Add({ true, W0, W1, MidX - 6.5f, MidX - 2.5f, 4.6f, A, B, false, F });
							Out.Add({ true, W0, W1, MidX + 2.5f, MidX + 6.5f, 4.6f, A, B, false, F });
						}
						else
						{
							const bool bGrand = (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda)
								|| (RA.Kind == ERoomKind::Colonnade && RB.Kind == ERoomKind::Rotunda)
								|| (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Colonnade);
							float CenterX = MidX;
							if (RA.Kind == ERoomKind::GrandStairwell || RB.Kind == ERoomKind::GrandStairwell)
							{
								CenterX = (GX == 0) ? -48.6f : 48.6f; // clear of the stairwell well / mezzanine landing at |X| in [51.6..62.6]!
							}
							const float HalfW = bGrand ? 3.0f : 2.3f;
							const float H = bGrand ? 5.2f : 4.6f;
							Out.Add({ true, W0, W1, CenterX - HalfW, CenterX + HalfW, H, A, B, bGrand, F });
						}
					}
				}
			}
			return Out;
		}();
		return List;
	}

	const TArray<FGrandStairSpec>& GrandStairs()
	{
		static const TArray<FGrandStairSpec> List = []()
		{
			TArray<FGrandStairSpec> Out;

			// Even floors (0 = F1->F2, 2 = F3->F4, 4 = F5->Rooftop): OPEN double-height switchbacks on the outer deck |Y| in [8.6, 18.0]!
			auto AddOpenEvenFloor = [&](int32 FloorIdx, int32 GX, int32 GY)
			{
				const FRoomSpec& R = Room(RoomIdAtCell(GX, GY, FloorIdx));
				const bool bClimbNorth = (GX == GridN - 1);
				const bool bEastSide = (GY == 3);
				const bool bToRoof = (FloorIdx == NumFloors - 1);
				const float SgnX = bClimbNorth ? 1.f : -1.f;
				const float MY = float(R.Center().Y);
				FGrandStairSpec S;
				S.RoomId = R.Id;
				S.Floor = FloorIdx;
				S.bClimbNorth = bClimbNorth;
				S.StartX = SgnX * 51.6f;
				S.EndX = SgnX * 58.2f;
				S.Y0 = MY - 2.0f;           // 4.0 m wide lower flight
				S.Y1 = MY + 2.0f;
				S.StartZ = FloorZ(FloorIdx);
				S.LandingZ = FloorZ(FloorIdx) + 3.30f;
				S.Steps = 18;
				S.LandX0 = bClimbNorth ? 58.2f : R.X0;
				S.LandX1 = bClimbNorth ? R.X1 : -58.2f;
				S.LandY0 = bEastSide ?   8.6f : -18.0f;
				S.LandY1 = bEastSide ?  18.0f :  -8.6f;
				S.bOpenToNextFloor = true;
				S.bOpensToRoof = bToRoof;
				S.UpperRoomId = bToRoof ? INDEX_NONE : RoomIdAtCell(GX, GY, FloorIdx + 1);
				S.UpperY0 = bEastSide ? 13.8f : -17.6f;
				S.UpperY1 = bEastSide ? 17.6f : -13.8f;
				S.UpperEndZ = FloorZ(FloorIdx + 1);
				S.HoleX0 = bClimbNorth ? 51.6f : R.X0;
				S.HoleX1 = bClimbNorth ? R.X1 : -51.6f;
				S.HoleY0 = S.LandY0;
				S.HoleY1 = S.LandY1;
				Out.Add(S);
			};

			// Odd floors (1 = F2->F3, 3 = F4->F5): OPEN double-height switchbacks on the solid inner gallery |Y| in [0.5, 8.0]!
			// Zero overlap against even floors' outer stairwell wells (|Y| in [8.6, 18.0])!
			auto AddOpenOddFloor = [&](int32 FloorIdx, int32 GX, int32 GY)
			{
				const FRoomSpec& R = Room(RoomIdAtCell(GX, GY, FloorIdx));
				const bool bClimbNorth = (GX == GridN - 1);
				const bool bEastSide = (GY == 3);
				const float SgnX = bClimbNorth ? 1.f : -1.f;
				FGrandStairSpec S;
				S.RoomId = R.Id;
				S.Floor = FloorIdx;
				S.bClimbNorth = bClimbNorth;
				S.StartX = SgnX * 51.6f;
				S.EndX = SgnX * 58.2f;
				S.Y0 = bEastSide ? 4.6f : -7.8f; // 3.2 m wide lower flight (clear of outer well balustrade at +/-8.46)
				S.Y1 = bEastSide ? 7.8f : -4.6f;
				S.StartZ = FloorZ(FloorIdx);
				S.LandingZ = FloorZ(FloorIdx) + 3.30f;
				S.Steps = 18;
				S.LandX0 = bClimbNorth ? 58.2f : R.X0;
				S.LandX1 = bClimbNorth ? R.X1 : -58.2f;
				S.LandY0 = bEastSide ? R.Y0 : -8.0f; // flush with center seam partition wall (+/-0.5) — zero gap!
				S.LandY1 = bEastSide ?  8.0f : R.Y1;
				S.bOpenToNextFloor = true;
				S.bOpensToRoof = false;
				S.UpperRoomId = RoomIdAtCell(GX, GY, FloorIdx + 1);
				S.UpperY0 = bEastSide ? 0.8f : -4.0f; // 3.2 m wide upper switchback flight!
				S.UpperY1 = bEastSide ? 4.0f : -0.8f;
				S.UpperEndZ = FloorZ(FloorIdx + 1);
				S.HoleX0 = bClimbNorth ? 51.6f : R.X0;
				S.HoleX1 = bClimbNorth ? R.X1 : -51.6f;
				S.HoleY0 = S.LandY0;
				S.HoleY1 = S.LandY1;
				Out.Add(S);
			};

			// All 20 grand staircases across Floors 1-5 -> Rooftop (4 corners x 5 storeys, 100% open!)
			const TPair<int32, int32> Corners[4] = { { 0, 2 }, { 5, 2 }, { 0, 3 }, { 5, 3 } };
			for (int32 F = 0; F < NumFloors; ++F)
			{
				for (const TPair<int32, int32>& C : Corners)
				{
					if ((F % 2) == 0) { AddOpenEvenFloor(F, C.Key, C.Value); }
					else              { AddOpenOddFloor(F, C.Key, C.Value); }
				}
			}

			return Out;
		}();
		return List;
	}

	bool IsInRoofStairHole(float X, float Y, float Margin)
	{
		for (const FGrandStairSpec& S : GrandStairs())
		{
			if (S.bOpensToRoof
				&& X >= S.HoleX0 - Margin && X <= S.HoleX1 + Margin
				&& Y >= S.HoleY0 - Margin && Y <= S.HoleY1 + Margin)
			{
				return true;
			}
		}
		return false;
	}

	const TCHAR* RoofZoneName(float X, float Y)
	{
		const float AX = FMath::Abs(X), AY = FMath::Abs(Y);
		if (FVector2D(X, Y).Size() <= 13.5f) { return TEXT("CENTRAL SKY SANCTUARY"); }
		if (AX >= 50.0f && AY >= 50.0f)
		{
			if (X < 0.f && Y < 0.f) { return TEXT("SW ROOFTOP WATCH-BASTION"); }
			if (X > 0.f && Y < 0.f) { return TEXT("NW ROOFTOP WATCH-BASTION"); }
			if (X < 0.f && Y > 0.f) { return TEXT("SE ROOFTOP WATCH-BASTION"); }
			return TEXT("NE ROOFTOP WATCH-BASTION");
		}
		if (AX >= 47.0f && AY >= 7.5f && AY <= 20.5f)
		{
			if (X < 0.f && Y < 0.f) { return TEXT("SW STAIRWELL PAVILION"); }
			if (X > 0.f && Y < 0.f) { return TEXT("NW STAIRWELL PAVILION"); }
			if (X < 0.f && Y > 0.f) { return TEXT("SE STAIRWELL PAVILION"); }
			return TEXT("NE STAIRWELL PAVILION");
		}
		if (AX >= 52.0f) { return (X < 0.f) ? TEXT("SOUTH BATTLEMENT WALK") : TEXT("NORTH BATTLEMENT WALK"); }
		if (AY >= 52.0f) { return (Y < 0.f) ? TEXT("WEST BATTLEMENT WALK")  : TEXT("EAST BATTLEMENT WALK"); }
		return TEXT("GRAND ROOFTOP COURTYARD");
	}

	bool GetStairHoleForRoom(int32 RoomId, bool bForFloorSlab, FBox2D& OutHole)
	{
		for (const FGrandStairSpec& S : GrandStairs())
		{
			if (!S.bOpenToNextFloor) { continue; }
			if ((bForFloorSlab && S.UpperRoomId == RoomId) || (!bForFloorSlab && S.RoomId == RoomId))
			{
				OutHole = FBox2D(FVector2D(S.HoleX0, S.HoleY0), FVector2D(S.HoleX1, S.HoleY1));
				return true;
			}
		}
		return false;
	}

	const TArray<FSealedGate>& SealedGates()
	{
		static const TArray<FSealedGate> List = []()
		{
			TArray<FSealedGate> Out;
			// Floor 1: 4 monumental fortified outer fortress gatehouses (SW, NW, SE, NE).
			// Floors 1-4 are all complete 4/4 — zero interior expansion seam gates remain!
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 1, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 1, 0) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 1, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 1, 0) });
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 4, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 4, 0) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 4, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 4, 0) });
			return Out;
		}();
		return List;
	}

	const TArray<FOuterWindow>& OuterWindows()
	{
		static const TArray<FOuterWindow> List = []()
		{
			TArray<FOuterWindow> Out;
			auto AddAlong = [&](EWallSide Side, const FRoomSpec& R, const TArray<float>& Centers, float HW = 0.90f)
			{
				const float FZ = R.BaseFloorZ();
				for (const float C : Centers)
				{
					Out.Add({ Side, C, HW, FZ + 1.55f, FZ + 4.45f, R.Id });
				}
			};
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float SgnY = (R.GY == 2) ? -1.f : 1.f;
				if (R.GX == 0 || R.GX == GridN - 1)
				{
					const EWallSide Side = (R.GX == 0) ? EWallSide::SouthOuter : EWallSide::NorthOuter;
					if (R.Kind == ERoomKind::Gatehouse)
					{
						AddAlong(Side, R, { MY - 6.6f, MY + 6.6f });
					}
					else if (R.Kind == ERoomKind::GrandStairwell)
					{
						if (R.Floor == 0)
						{
							// Clear of the wider open switchback mezzanine landing (|Y| in [8.6, 18.0]) on all 4 corners!
							AddAlong(Side, R, { SgnY * 20.1f, SgnY * 4.5f }, 0.85f);
						}
						else if ((R.Floor % 2) == 1)
						{
							// Odd storeys (Floor 2, Floor 4): twin upper lancet windows illuminating the outer-deck stairwell well!
							AddAlong(Side, R, { SgnY * 15.6f, SgnY * 11.0f }, 0.90f);
						}
						else
						{
							// Upper even storeys (Floor 3+): twin windows illuminating the inner-deck well + outer promenade window!
							AddAlong(Side, R, { SgnY * 20.1f, SgnY * 6.0f, SgnY * 2.5f }, 0.85f);
						}
					}
					else
					{
						AddAlong(Side, R, { MY - 5.2f, MY, MY + 5.2f });
					}
				}
				if (R.GY == 0)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::WestOuter, R, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::WestOuter, R, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::WestOuter, R, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
				}
				if (R.GY == GridN - 1)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::EastOuter, R, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::EastOuter, R, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::EastOuter, R, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
				}
			}
			return Out;
		}();
		return List;
	}

	const TArray<FPillarSpec>& Pillars()
	{
		static const TArray<FPillarSpec> List = []()
		{
			TArray<FPillarSpec> P;
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				switch (R.Kind)
				{
				case ERoomKind::Bastion:
					P.Add({ FVector2D(MX, MY), 2.35f, true, R.Id });
					break;
				case ERoomKind::Gatehouse:
					for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX, MY + DY), 0.66f, false, R.Id }); }
					break;
				case ERoomKind::GrandStairwell:
				{
					const float SgnX = (R.GX == 0) ? -1.f : 1.f;
					const float SgnY = (R.GY == 2) ? -1.f : 1.f;
					if ((R.Floor % 2) == 1)
					{
						// Odd storeys (Floor 2, Floor 4): columns frame the outer-deck well & inner-deck stair cleanly!
						P.Add({ FVector2D(SgnX * 48.2f, SgnY * 19.2f), 0.62f, false, R.Id });
						P.Add({ FVector2D(SgnX * 48.2f, SgnY *  8.4f), 0.62f, false, R.Id });
					}
					else if (R.Floor > 0)
					{
						// Upper even storeys (Floor 3+): columns frame the inner-deck well & outer-deck stair cleanly!
						P.Add({ FVector2D(SgnX * 48.2f, SgnY * 18.8f), 0.62f, false, R.Id });
						P.Add({ FVector2D(SgnX * 48.2f, SgnY *  8.4f), 0.62f, false, R.Id });
					}
					else
					{
						const float ApproachX = SgnX * 48.6f;
						for (const float DY : { -5.4f, 5.4f }) { P.Add({ FVector2D(ApproachX, MY + DY), 0.62f, false, R.Id }); }
					}
					break;
				}
				case ERoomKind::Cloister:
					for (const float DX : { -5.5f, 0.f, 5.5f }) { P.Add({ FVector2D(MX + DX, MY), 0.62f, false, R.Id }); }
					break;
				case ERoomKind::GreatHall:
				case ERoomKind::Colonnade:
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					for (const float DX : { -6.0f, 0.f, 6.0f })
					{
						for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.68f, false, R.Id }); }
					}
					break;
				case ERoomKind::Rotunda:
					for (const float DX : { -5.0f, 5.0f })
					{
						for (const float DY : { -5.0f, 5.0f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.78f, false, R.Id }); }
					}
					break;
				default:
					for (const float DX : { -5.6f, 5.6f })
					{
						for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.62f, false, R.Id }); }
					}
					break;
				}
			}
			return P;
		}();
		return List;
	}

	const TArray<FTorchSpec>& Torches()
	{
		static const TArray<FTorchSpec> List = []()
		{
			TArray<FTorchSpec> T;

			// Exact per-floor safety guard: NEVER mount a wall torch inside any doorway, outer window, or sealed gate opening!
			auto IsClearOfOpenings = [](float X, float Y, int32 Floor) -> bool
			{
				constexpr float Margin = 0.55f;
				for (const FDoorway& D : Doorways())
				{
					if (D.Floor == Floor && D.ContainsXY(X, Y, Margin)) { return false; }
				}
				for (const FOuterWindow& W : OuterWindows())
				{
					if (Room(W.RoomId).Floor != Floor) { continue; }
					const bool bAlongY = (W.Side == EWallSide::SouthOuter || W.Side == EWallSide::NorthOuter);
					const float WallCoord = (W.Side == EWallSide::SouthOuter) ? BandMin[0]
						: (W.Side == EWallSide::NorthOuter) ? BandMax[GridN - 1]
						: (W.Side == EWallSide::WestOuter) ? BandMin[0] : BandMax[GridN - 1];
					const float Fixed = bAlongY ? X : Y;
					const float Along = bAlongY ? Y : X;
					if (FMath::Abs(Fixed - WallCoord) < 0.8f && FMath::Abs(Along - W.CenterAlong) < W.HalfWidth + Margin)
					{
						return false;
					}
				}
				for (const FSealedGate& G : SealedGates())
				{
					if (Room(G.RoomId).Floor != Floor) { continue; }
					const bool bAlongY = (G.Side == EWallSide::SouthOuter || G.Side == EWallSide::NorthOuter || G.Side == EWallSide::NorthSeam);
					const float WallCoord = (G.Side == EWallSide::SouthOuter) ? BandMin[0]
						: (G.Side == EWallSide::NorthOuter) ? BandMax[GridN - 1]
						: (G.Side == EWallSide::NorthSeam)  ? BandMax[2]
						: BandMax[2]; // EastSeam at Y = -0.5
					const float Fixed = bAlongY ? X : Y;
					const float Along = bAlongY ? Y : X;
					if (FMath::Abs(Fixed - WallCoord) < 0.8f && FMath::Abs(Along - G.CenterAlong) < G.Width * 0.5f + Margin)
					{
						return false;
					}
				}
				return true;
			};

			auto Add = [&](float X, float Y, float NX, float NY, const FRoomSpec& R, float ZOverride = -1.f)
			{
				if (ZOverride < 0.f && !IsClearOfOpenings(X, Y, R.Floor))
				{
					return;
				}
				const float Z = (ZOverride > 0.f) ? ZOverride : (R.BaseFloorZ() + 2.65f);
				T.Add({ FVector(X, Y, Z), FVector2D(NX, NY).GetSafeNormal(), R.Id });
			};

			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float FZ = R.BaseFloorZ();
				if (R.Kind == ERoomKind::Bastion)
				{
					Add(MX + 2.38f, MY,  1.f,  0.f, R);
					Add(MX - 2.38f, MY, -1.f,  0.f, R);
					Add(MX, MY + 2.38f,  0.f,  1.f, R);
					Add(MX, MY - 2.38f,  0.f, -1.f, R);
					const float Sx = (R.GX == 0) ? R.X0 : R.X1;
					const float SxN = (R.GX == 0) ? 1.f : -1.f;
					Add(Sx, MY - 2.6f, SxN, 0.f, R);
					Add(Sx, MY + 2.6f, SxN, 0.f, R);
					const float Sy = (R.GY == 0) ? R.Y0 : R.Y1;
					const float SyN = (R.GY == 0) ? 1.f : -1.f;
					Add(MX - 2.2f, Sy, 0.f, SyN, R);
					Add(MX + 2.2f, Sy, 0.f, SyN, R);
				}
				else if (R.Kind == ERoomKind::GrandStairwell)
				{
					const float SgnX = (R.GX == 0) ? -1.f : 1.f;
					const float SgnY = (R.GY == 2) ? -1.f : 1.f;
					const float OuterX = (R.GX == 0) ? R.X0 : R.X1;
					const float OuterN = (R.GX == 0) ? 1.f : -1.f;
					const float InnerX = (R.GX == 0) ? R.X1 : R.X0;
					const float InnerN = -OuterN;
					const float OuterSideY = (R.GY == 2) ? R.Y0 : R.Y1;
					const float OuterSideN = (R.GY == 2) ? 1.f : -1.f;
					const float SeamSideY  = (R.GY == 2) ? R.Y1 : R.Y0;
					const float SeamSideN  = -OuterSideN;
					const bool bOpenUp = (R.Floor < NumFloors);
					if ((R.Floor % 2) == 1)
					{
						// Odd storeys (Floor 2, Floor 4): outer-deck well from below + inner-deck stair going up!
						Add(OuterX, SgnY * 13.3f, OuterN, 0.f, R);
						if (bOpenUp)
						{
							Add(OuterX, SgnY * 6.2f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
							Add(OuterX, SgnY * 2.4f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
						}
						else
						{
							Add(OuterX, SgnY * 4.4f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
						}
						Add(InnerX, MY - 4.4f, InnerN, 0.f, R);
						Add(InnerX, MY + 4.4f, InnerN, 0.f, R);
						Add(MX, OuterSideY, 0.f, OuterSideN, R);
						if (!bOpenUp)
						{
							// When open upward, inner-deck upper switchback masonry runs right along SeamSideY (skip wall sconce there!).
							Add(SgnX * 55.0f, SeamSideY, 0.f, SeamSideN, R);
						}
					}
					else if (R.Floor > 0)
					{
						// Upper even storeys (Floor 3+): inner-deck well from below + outer-deck stair going up!
						Add(OuterX, SgnY * 4.25f, OuterN, 0.f, R);
						if (bOpenUp)
						{
							Add(OuterX, SgnY * 11.25f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
							Add(OuterX, SgnY * 15.70f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
						}
						else
						{
							Add(OuterX, SgnY * 13.20f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
						}
						Add(InnerX, MY - 4.4f, InnerN, 0.f, R);
						Add(InnerX, MY + 4.4f, InnerN, 0.f, R);
						Add(SgnX * 55.0f, OuterSideY, 0.f, OuterSideN, R);
						Add(SgnX * 55.0f, SeamSideY,  0.f, SeamSideN,  R);
					}
					else
					{
						const float MZ = FZ + 3.30f + 2.05f;
						Add(OuterX, MY - 2.6f, OuterN, 0.f, R, MZ);
						Add(OuterX, MY + 2.6f, OuterN, 0.f, R, MZ);
						Add(InnerX, MY - 4.4f, InnerN, 0.f, R);
						Add(InnerX, MY + 4.4f, InnerN, 0.f, R);
						Add(MX, R.Y0, 0.f,  1.f, R);
						Add(MX, R.Y1, 0.f, -1.f, R);
					}
				}
				else
				{
					// South & North walls: flank the central arch / expansion gate cleanly
					Add(R.X0, MY - 4.4f,  1.f, 0.f, R);
					Add(R.X0, MY + 4.4f,  1.f, 0.f, R);
					Add(R.X1, MY - 4.4f, -1.f, 0.f, R);
					Add(R.X1, MY + 4.4f, -1.f, 0.f, R);

					const int32 WestNb = RoomIdAtCell(R.GX, R.GY - 1, R.Floor);
					const int32 EastNb = RoomIdAtCell(R.GX, R.GY + 1, R.Floor);
					const bool bWestTwin = WestNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(WestNb).Kind));
					const bool bEastTwin = EastNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(EastNb).Kind));

					if (bWestTwin)
					{
						Add(MX - 8.0f, R.Y0, 0.f, 1.f, R);
						Add(MX,        R.Y0, 0.f, 1.f, R);
						Add(MX + 8.0f, R.Y0, 0.f, 1.f, R);
					}
					else if (R.GY == 0 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y0, 0.f, 1.f, R);
						Add(MX,        R.Y0, 0.f, 1.f, R);
						Add(MX + 4.7f, R.Y0, 0.f, 1.f, R);
					}
					else
					{
						Add(MX - 4.4f, R.Y0, 0.f, 1.f, R);
						Add(MX + 4.4f, R.Y0, 0.f, 1.f, R);
					}

					if (bEastTwin)
					{
						Add(MX - 8.0f, R.Y1, 0.f, -1.f, R);
						Add(MX,        R.Y1, 0.f, -1.f, R);
						Add(MX + 8.0f, R.Y1, 0.f, -1.f, R);
					}
					else if (R.GY == GridN - 1 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y1, 0.f, -1.f, R);
						Add(MX,        R.Y1, 0.f, -1.f, R);
						Add(MX + 4.7f, R.Y1, 0.f, -1.f, R);
					}
					else
					{
						Add(MX - 4.4f, R.Y1, 0.f, -1.f, R);
						Add(MX + 4.4f, R.Y1, 0.f, -1.f, R);
					}
				}
			}
			return T;
		}();
		return List;
	}

	const TArray<FBrazierSpec>& Braziers()
	{
		static const TArray<FBrazierSpec> List = []()
		{
			TArray<FBrazierSpec> B;
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float FZ = R.BaseFloorZ();
				switch (R.Kind)
				{
				case ERoomKind::Gatehouse:
				{
					const float GX = (R.GX == 0) ? (R.X0 + 2.8f) : (R.X1 - 2.8f);
					B.Add({ FVector(GX, MY - 4.2f, FZ), R.Id });
					B.Add({ FVector(GX, MY + 4.2f, FZ), R.Id });
					break;
				}
				case ERoomKind::GrandStairwell:
				{
					const float SgnX = (R.GX == 0) ? -1.f : 1.f;
					const float SgnY = (R.GY == 2) ? -1.f : 1.f;
					const bool bOpenUp = (R.Floor < NumFloors);
					if (R.Floor == 0)
					{
						// Clear of BOTH the lower flight and upper switchback masonry on all 4 corners!
						B.Add({ FVector(SgnX * 50.4f, SgnY * 18.8f, FZ), R.Id });
						B.Add({ FVector(SgnX * 50.4f, SgnY *  7.8f, FZ), R.Id });
					}
					else if ((R.Floor % 2) == 1)
					{
						// Odd storeys (Floor 2, Floor 4): clear of inner-deck open flight when next floor exists!
						B.Add({ FVector(SgnX * 50.4f, SgnY * 19.2f, FZ), R.Id });
						B.Add({ FVector(SgnX * 50.0f, SgnY * (bOpenUp ? 9.2f : 7.8f), FZ), R.Id });
					}
					else
					{
						// Upper even storeys (Floor 3+): clear of outer-deck open switchback when Floor 4 exists!
						B.Add({ FVector(SgnX * 50.4f, SgnY * (bOpenUp ? 18.8f : 16.2f), FZ), R.Id });
						B.Add({ FVector(SgnX * 50.0f, SgnY *  6.2f, FZ), R.Id });
					}
					break;
				}
				case ERoomKind::GreatHall:
					for (const float DX : { -6.0f, 6.0f })
					{
						for (const float DY : { -3.3f, 3.3f }) { B.Add({ FVector(MX + DX, MY + DY, FZ), R.Id }); }
					}
					break;
				case ERoomKind::Colonnade:
					B.Add({ FVector(MX, MY - 3.5f, FZ), R.Id });
					B.Add({ FVector(MX, MY + 3.5f, FZ), R.Id });
					break;
				case ERoomKind::Rotunda:
					for (const float DX : { -3.2f, 3.2f })
					{
						for (const float DY : { -3.2f, 3.2f }) { B.Add({ FVector(MX + DX, MY + DY, FZ), R.Id }); }
					}
					break;
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					B.Add({ FVector(MX - 6.0f, MY - 3.4f, FZ), R.Id });
					B.Add({ FVector(MX - 6.0f, MY + 3.4f, FZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY - 4.6f, FZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY + 4.6f, FZ), R.Id });
					break;
				case ERoomKind::Chapel:
					B.Add({ FVector(MX + 4.8f, MY - 3.2f, FZ), R.Id });
					B.Add({ FVector(MX + 4.8f, MY + 3.2f, FZ), R.Id });
					break;
				default:
					break;
				}
			}
			return B;
		}();
		return List;
	}

	const TArray<FVector2D>& RoofBraziers()
	{
		static const TArray<FVector2D> List = []()
		{
			TArray<FVector2D> B;
			// 4 elevated Corner Watch-Bastion beacon braziers (on Z = 34.50 m corner platforms!)
			for (const float SX : { -57.6f, 57.6f })
			{
				for (const float SY : { -57.6f, 57.6f }) { B.Add(FVector2D(SX, SY)); }
			}
			// 8 Stairwell Exit Pavilion flanking watch-braziers (clear of exit walkways at |Y| in [13.8, 17.6])
			for (const float SX : { -48.2f, 48.2f })
			{
				for (const float SgnY : { -1.f, 1.f })
				{
					B.Add(FVector2D(SX, SgnY * 12.4f));
					B.Add(FVector2D(SX, SgnY * 19.0f));
				}
			}
			// 4 Central Sovereign Sky Sanctuary corner braziers
			for (const float SX : { -11.5f, 11.5f })
			{
				for (const float SY : { -11.5f, 11.5f }) { B.Add(FVector2D(SX, SY)); }
			}
			// 8 Cardinal Battlement Walk braziers lining the 4 outer fortress parapets
			for (const float SX : { -58.5f, 58.5f })
			{
				for (const float SY : { -34.0f, 34.0f }) { B.Add(FVector2D(SX, SY)); }
			}
			for (const float SY : { -58.5f, 58.5f })
			{
				for (const float SX : { -34.0f, 34.0f }) { B.Add(FVector2D(SX, SY)); }
			}
			return B;
		}();
		return List;
	}

	float InteriorWalkableAreaM2(int32 FloorFilter)
	{
		if (FloorFilter == RoofFloorIndex)
		{
			const float Span = BandMax[GridN - 1] - BandMin[0]; // 125.2 m
			float Area = Span * Span;
			for (const FGrandStairSpec& S : GrandStairs())
			{
				if (S.bOpensToRoof) { Area -= (S.HoleX1 - S.HoleX0) * (S.HoleY1 - S.HoleY0); }
			}
			return Area;
		}
		float Sum = 0.f;
		for (const FRoomSpec& R : Rooms())
		{
			if (FloorFilter >= 0 && R.Floor != FloorFilter) { continue; }
			float Area = R.AreaM2();
			FBox2D Hole(ForceInit);
			if (GetStairHoleForRoom(R.Id, true, Hole))
			{
				Area -= float(Hole.GetSize().X * Hole.GetSize().Y);
			}
			Sum += FMath::Max(0.f, Area);
		}
		for (const FDoorway& D : Doorways())
		{
			if (FloorFilter >= 0 && D.Floor != FloorFilter) { continue; }
			Sum += D.Width() * (D.WallMax - D.WallMin);
		}
		return Sum;
	}

	int32 RoomAt(float X, float Y, float FeetZ)
	{
		const int32 TargetFloor = FloorIndexAtZ(FeetZ);
		if (TargetFloor >= NumFloors)
		{
			return INDEX_NONE; // Open-air Rooftop above Floor 5!
		}
		for (const FRoomSpec& R : Rooms())
		{
			if (R.Floor == TargetFloor && R.Contains(X, Y))
			{
				return R.Id;
			}
		}
		// Fallback downward through lower floors if queried outside an upper partial floor's built footprint.
		for (int32 F = TargetFloor - 1; F >= 0; --F)
		{
			for (const FRoomSpec& R : Rooms())
			{
				if (R.Floor == F && R.Contains(X, Y)) { return R.Id; }
			}
		}
		return INDEX_NONE;
	}

	float DistanceInsideCastle(float X, float Y)
	{
		return FMath::Min(FMath::Min(X - BandMin[0], BandMax[GridN - 1] - X), FMath::Min(Y - BandMin[0], BandMax[GridN - 1] - Y));
	}

	bool IsWalkableXY(float X, float Y, int32 Floor)
	{
		if (Floor == RoofFloorIndex)
		{
			return X >= BandMin[0] && X <= BandMax[GridN - 1]
				&& Y >= BandMin[0] && Y <= BandMax[GridN - 1]
				&& !IsInRoofStairHole(X, Y);
		}
		const float QueryZ = FloorZ(Floor) + 1.f;
		const int32 RId = RoomAt(X, Y, QueryZ);
		if (RId != INDEX_NONE && Room(RId).Floor == Floor) { return true; }
		for (const FDoorway& D : Doorways())
		{
			if (D.Floor == Floor && D.ContainsXY(X, Y)) { return true; }
		}
		return false;
	}

	float FloorHeightAt(float X, float Y, float FeetZ)
	{
		// Check stairs from top floor down so upper flights & Floor-2 stairs take priority when the player is elevated.
		for (int32 i = GrandStairs().Num() - 1; i >= 0; --i)
		{
			const FGrandStairSpec& S = GrandStairs()[i];
			const float LoX = FMath::Min(S.StartX, S.EndX);
			const float HiX = FMath::Max(S.StartX, S.EndX);

			// Upper switchback flight (climbs back from EndX -> StartX along UpperY0..UpperY1, LandingZ -> UpperEndZ)
			if (S.bOpenToNextFloor && FeetZ >= S.LandingZ - 0.8f && FeetZ <= S.UpperEndZ + 2.0f)
			{
				if (X >= LoX - 0.1f && X <= HiX + 0.1f && Y >= S.UpperY0 - 0.1f && Y <= S.UpperY1 + 0.1f)
				{
					const float T = FMath::Clamp((X - S.EndX) / (S.StartX - S.EndX), 0.f, 1.f);
					return FMath::Lerp(S.LandingZ, S.UpperEndZ, T);
				}
			}

			// Mezzanine landing
			if (FeetZ >= S.StartZ + 1.5f && FeetZ <= S.LandingZ + 2.5f)
			{
				if (X >= S.LandX0 - 0.1f && X <= S.LandX1 + 0.1f && Y >= S.LandY0 - 0.1f && Y <= S.LandY1 + 0.1f)
				{
					return S.LandingZ;
				}
			}

			// Lower flight (StartX -> EndX along Y0..Y1, StartZ -> LandingZ)
			if (FeetZ >= S.StartZ - 0.5f && FeetZ <= S.LandingZ + 1.5f)
			{
				if (X >= LoX - 0.1f && X <= HiX + 0.1f && Y >= S.Y0 - 0.1f && Y <= S.Y1 + 0.1f)
				{
					const float T = FMath::Clamp((X - S.StartX) / (S.EndX - S.StartX), 0.f, 1.f);
					return FMath::Lerp(S.StartZ, S.LandingZ, T);
				}
			}
		}

		// Open-air Grand Castle Rooftop (Z = 33.50 m, plus elevated corner watch-bastions & central Sky Sanctuary dais!)
		if (FeetZ >= RoofZ - 1.2f && IsWalkableXY(X, Y, RoofFloorIndex))
		{
			const float AX = FMath::Abs(X), AY = FMath::Abs(Y);
			if (AX >= 52.6f && AY >= 52.6f)
			{
				return RoofZ + 1.0f;
			}
			if (AX >= 50.6f && AX < 52.6f && AY >= 54.6f && AY <= 60.6f)
			{
				return FMath::Lerp(RoofZ, RoofZ + 1.0f, FMath::Clamp((AX - 50.6f) / 2.0f, 0.f, 1.f));
			}
			const float Dist0 = FVector2D(X, Y).Size();
			if (Dist0 <= 8.2f) { return RoofZ + 0.48f; }
			if (Dist0 <= 9.1f) { return RoofZ + 0.32f; }
			if (Dist0 <= 10.0f) { return RoofZ + 0.16f; }
			return RoofZ;
		}

		// Floor 5 rooms (including elevated ceremonial daises in Apex Imperial Hall, Apex Sovereign Throne & Crown Sky Ballroom!)
		if (FeetZ >= FloorZ(4) - 1.2f && IsWalkableXY(X, Y, 4))
		{
			for (const int32 DaisRoom : { RoomIdAtCell(1, 1, 4), RoomIdAtCell(4, 1, 4), RoomIdAtCell(4, 4, 4) })
			{
				const FVector2D C = Room(DaisRoom).Center();
				if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
				{
					return FloorZ(4) + 0.48f;
				}
			}
			return FloorZ(4);
		}

		// Floor 4 rooms (including elevated ceremonial daises in High Citadel Throne, Zenith Imperial Hall & Sovereign Sky Throne!)
		if (FeetZ >= FloorZ(3) - 1.2f && IsWalkableXY(X, Y, 3))
		{
			for (const int32 DaisRoom : { RoomIdAtCell(1, 1, 3), RoomIdAtCell(4, 1, 3), RoomIdAtCell(4, 4, 3) })
			{
				const FVector2D C = Room(DaisRoom).Center();
				if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
				{
					return FloorZ(3) + 0.48f;
				}
			}
			return FloorZ(3);
		}

		// Floor 3 rooms (including elevated ceremonial daises in High Sovereign Hall, High Imperial Throne & Celestial Ballroom!)
		if (FeetZ >= FloorZ(2) - 1.2f && IsWalkableXY(X, Y, 2))
		{
			for (const int32 DaisRoom : { RoomIdAtCell(1, 1, 2), RoomIdAtCell(4, 1, 2), RoomIdAtCell(4, 4, 2) })
			{
				const FVector2D C = Room(DaisRoom).Center();
				if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
				{
					return FloorZ(2) + 0.48f;
				}
			}
			return FloorZ(2);
		}

		// Floor 2 rooms (including elevated ceremonial daises in High Royal Council & Grand Imperial Ballroom!)
		if (FeetZ >= FloorZ(1) - 1.2f && IsWalkableXY(X, Y, 1))
		{
			for (const int32 DaisRoom : { RoomIdAtCell(4, 1, 1), RoomIdAtCell(4, 4, 1) })
			{
				const FVector2D C = Room(DaisRoom).Center();
				if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
				{
					return FloorZ(1) + 0.48f;
				}
			}
			return FloorZ(1);
		}

		// Floor 1 Grand Throne Hall (Room 13) & Imperial Ballroom (Room 31) elevated central ceremonial daises
		for (const int32 DaisRoom : { RoomIdAtCell(4, 1, 0), RoomIdAtCell(4, 4, 0) })
		{
			const FVector2D C = Room(DaisRoom).Center();
			if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
			{
				return BaseZ + 0.48f;
			}
		}
		return FloorZ(0);
	}
}
