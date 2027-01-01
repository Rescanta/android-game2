#include "Net/InternetPlay.h"

#include "Game/GameSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/InternetRules.h"

// Epic's five values (INTERNET_PRODUCT_ID ...): written by tools/stamp-build.sh from outside git.
#if __has_include("Net/InternetKeys.h")
#include "Net/InternetKeys.h"
#endif
#if defined(INTERNET_PRODUCT_ID) && defined(WITH_EOS_SDK) && WITH_EOS_SDK
#define INTERNET_PLAY 1
#else
#define INTERNET_PLAY 0
#endif

#if INTERNET_PLAY
#include "EOSShared.h"
#include "IEOSSDKManager.h"
#include "eos_connect.h"
#include "eos_lobby.h"
#include "eos_p2p.h"
#include "eos_sdk.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogInternetPlay, Log, All);

#if INTERNET_PLAY

namespace InternetPlayLocal
{
	constexpr uint8 GameChannel = 0;  // Unreal's packets
	constexpr uint8 HelloChannel = 1; // the joining phone's knock on the door
	const TCHAR* const ConfigName = TEXT("Guns");

	EOS_P2P_SocketId SocketId()
	{
		EOS_P2P_SocketId Id = {};
		Id.ApiVersion = EOS_P2P_SOCKETID_API_LATEST;
		FCStringAnsi::Strncpy(Id.SocketName, "GUNS", EOS_P2P_SOCKETID_SOCKETNAME_SIZE);
		return Id;
	}

	bool IsOurs(const EOS_P2P_SocketId* Id)
	{
		return Id && FCStringAnsi::Strcmp(Id->SocketName, "GUNS") == 0;
	}

	/** An EOS error in words for the player. */
	FString Words(EOS_EResult R)
	{
		switch (R)
		{
		case EOS_EResult::EOS_NoConnection:
		case EOS_EResult::EOS_TimedOut: return TEXT("No internet connection");
		case EOS_EResult::EOS_NotFound: return TEXT("There is no game with that code");
		default: return FString::Printf(TEXT("The internet service said no (%s)"), *LexToString(R));
		}
	}

	/** Callbacks carry the number of the try they belong to: answers to a try that was given up are ignored. */
	void* Tag(int32 Try) { return reinterpret_cast<void*>(UPTRINT(Try)); }
}

struct FInternetPlay::FImpl
{
	struct FPeer
	{
		EOS_ProductUserId User = nullptr;
		TUniquePtr<FLocalUdp> Udp; // Unreal sees the friend as this port of its own phone
		uint32 Visit = 0; // the number in its hello (0 = not come yet)
	};

	IEOSPlatformHandlePtr Platform;
	EOS_HConnect Connect = nullptr;
	EOS_HLobby Lobby = nullptr;
	EOS_HP2P P2P = nullptr;
	EOS_ProductUserId Me = nullptr;
	EOS_HLobbySearch Search = nullptr;
	FString Room;          // the open room's name (host)
	int32 Try = 0;         // number of the Host / Join going on
	int32 CodeTriesLeft = 0;
	TArray<FPeer> Peers;   // host: the friend; joining phone: the host
	double KnockedAt = 0.0;
	uint32 Visit = 1;      // joining phone: another number for every try, so that the host can tell a game started anew
	TMap<FString, EOS_ProductUserId> Owners; // of the games found
	double SearchedAt = 0.0;
	bool bSearching = false;
	FString Told;          // what Epic knows of this phone's own game
	double ToldAt = 0.0;
	int32 ClientPort = 0;  // joining phone: the port Unreal sends from
	EOS_NotificationId OnRequest = EOS_INVALID_NOTIFICATIONID, OnEstablished = EOS_INVALID_NOTIFICATIONID,
		OnClosed = EOS_INVALID_NOTIFICATIONID, OnExpiring = EOS_INVALID_NOTIFICATIONID;

	static FInternetPlay& Play() { return FInternetPlay::Get(); }
	static FImpl& Self() { return *Play().Impl; }
	static bool IsCurrent(const void* ClientData) { return ClientData == InternetPlayLocal::Tag(Self().Try) && Play().State != EState::Off && Play().State != EState::Failed; }

	bool Start()
	{
		if (P2P)
		{
			return true;
		}
		IEOSSDKManager* Manager = IEOSSDKManager::Get();
		if (!Manager || !Manager->IsInitialized())
		{
			return false;
		}
		FEOSSDKPlatformConfig Config;
		Config.Name = InternetPlayLocal::ConfigName;
		Config.ProductId = INTERNET_PRODUCT_ID;
		Config.SandboxId = INTERNET_SANDBOX_ID;
		Config.DeploymentId = INTERNET_DEPLOYMENT_ID;
		Config.ClientId = INTERNET_CLIENT_ID;
		Config.ClientSecret = INTERNET_CLIENT_SECRET;
		Config.bDisableOverlay = true;
		Config.bDisableSocialOverlay = true;
		Config.bEnableRTC = false; // no voice
		Manager->AddPlatformConfig(Config, true);
		Platform = Manager->CreatePlatform(Config.Name);
		if (!Platform)
		{
			return false;
		}
		const EOS_HPlatform H = *Platform;
		Connect = EOS_Platform_GetConnectInterface(H);
		Lobby = EOS_Platform_GetLobbyInterface(H);
		P2P = EOS_Platform_GetP2PInterface(H);
		return Connect && Lobby && P2P;
	}

	/** Strangers don't connect straight unless both have switched the relay off in SETTINGS: each would see the other's IP address. Friends do if they can (faster). */
	void UseRelay(bool bAlways)
	{
#if !UE_BUILD_SHIPPING
		bAlways &= !FParse::Param(FCommandLine::Get(), TEXT("norelay"));
		bAlways |= FParse::Param(FCommandLine::Get(), TEXT("internetrelay")); // (tests: as between phones that can't reach each other straight)
#endif
		EOS_P2P_SetRelayControlOptions O = {};
		O.ApiVersion = EOS_P2P_SETRELAYCONTROL_API_LATEST;
		O.RelayControl = bAlways ? EOS_ERelayControl::EOS_RC_ForceRelays : EOS_ERelayControl::EOS_RC_AllowRelays;
		EOS_P2P_SetRelayControl(P2P, &O);
	}

	// ---------------------------------------------------------------- who this phone is (no account: a random id)

	void Login()
	{
		if (Me && EOS_Connect_GetLoginStatus(Connect, Me) == EOS_ELoginStatus::EOS_LS_LoggedIn)
		{
			LoggedIn();
			return;
		}
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("internetnewid")))
		{
			// Two games on one PC (tests): each needs an id of its own.
			EOS_Connect_DeleteDeviceIdOptions O = {};
			O.ApiVersion = EOS_CONNECT_DELETEDEVICEID_API_LATEST;
			EOS_Connect_DeleteDeviceId(Connect, &O, InternetPlayLocal::Tag(Try), [](const EOS_Connect_DeleteDeviceIdCallbackInfo* Info)
			{
				if (EOS_EResult_IsOperationComplete(Info->ResultCode) && IsCurrent(Info->ClientData))
				{
					Self().MakeDeviceId();
				}
			});
			return;
		}
#endif
		MakeDeviceId();
	}

	void MakeDeviceId()
	{
		EOS_Connect_CreateDeviceIdOptions O = {};
		O.ApiVersion = EOS_CONNECT_CREATEDEVICEID_API_LATEST;
		O.DeviceModel = "Phone"; // (not the real model: nobody needs to know)
		EOS_Connect_CreateDeviceId(Connect, &O, InternetPlayLocal::Tag(Try), [](const EOS_Connect_CreateDeviceIdCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode) || !IsCurrent(Info->ClientData))
			{
				return;
			}
			if (Info->ResultCode == EOS_EResult::EOS_Success || Info->ResultCode == EOS_EResult::EOS_DuplicateNotAllowed) // (there already: fine)
			{
				Self().LoginWithDeviceId();
				return;
			}
			Play().Fail(InternetPlayLocal::Words(Info->ResultCode));
		});
	}

	void LoginWithDeviceId()
	{
		EOS_Connect_Credentials Credentials = {};
		Credentials.ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST;
		Credentials.Type = EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN;
		EOS_Connect_UserLoginInfo User = {};
		User.ApiVersion = EOS_CONNECT_USERLOGININFO_API_LATEST;
		User.DisplayName = "Player";
		EOS_Connect_LoginOptions O = {};
		O.ApiVersion = EOS_CONNECT_LOGIN_API_LATEST;
		O.Credentials = &Credentials;
		O.UserLoginInfo = &User;
		EOS_Connect_Login(Connect, &O, InternetPlayLocal::Tag(Try), [](const EOS_Connect_LoginCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode) || !IsCurrent(Info->ClientData))
			{
				return;
			}
			if (Info->ResultCode == EOS_EResult::EOS_Success)
			{
				Self().Me = Info->LocalUserId;
				Self().LoggedIn();
			}
			else if (Info->ResultCode == EOS_EResult::EOS_InvalidUser && Info->ContinuanceToken)
			{
				Self().CreateUser(Info->ContinuanceToken); // the first time on this phone
			}
			else if (Play().State == EState::LoggingIn) // (a login that can't be renewed doesn't end the game going on)
			{
				Play().Fail(InternetPlayLocal::Words(Info->ResultCode));
			}
		});
	}

	void CreateUser(EOS_ContinuanceToken Token)
	{
		EOS_Connect_CreateUserOptions O = {};
		O.ApiVersion = EOS_CONNECT_CREATEUSER_API_LATEST;
		O.ContinuanceToken = Token;
		EOS_Connect_CreateUser(Connect, &O, InternetPlayLocal::Tag(Try), [](const EOS_Connect_CreateUserCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode) || !IsCurrent(Info->ClientData))
			{
				return;
			}
			if (Info->ResultCode != EOS_EResult::EOS_Success)
			{
				Play().Fail(InternetPlayLocal::Words(Info->ResultCode));
				return;
			}
			Self().Me = Info->LocalUserId;
			Self().LoggedIn();
		});
	}

	void LoggedIn()
	{
		if (Play().State != EState::LoggingIn)
		{
			return; // only the login renewed in the middle of a game
		}
		Listen();
		if (Play().bHost)
		{
			Play().SetState(EState::OpeningRoom);
			CodeTriesLeft = InternetRules::CodeTries;
			UseRelay(Play().bPublic && FGameSettings::Get().bRelay);
			OpenRoom();
		}
		else if (Play().bBrowse)
		{
			Play().SetState(EState::Browsing);
			SearchedAt = 0.0;
		}
		else
		{
			Play().SetState(EState::Finding);
			UseRelay(false);
			FindRoom();
		}
	}

	// ---------------------------------------------------------------- the room

	void OpenRoom()
	{
		FRandomStream Rng(int32(FPlatformTime::Cycles64() ^ uint64(GetTypeHash(FGuid::NewGuid()))));
		FString NewCode = InternetRules::MakeCode(Rng);
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("internetcode="), NewCode);
#endif
		Play().Code = NewCode;
		--CodeTriesLeft;
		const FTCHARToUTF8 RoomId(*InternetRules::RoomId(NewCode));
		EOS_Lobby_CreateLobbyOptions O = {};
		O.ApiVersion = EOS_LOBBY_CREATELOBBY_API_LATEST;
		O.LocalUserId = Me;
		O.MaxLobbyMembers = 2;
		O.PermissionLevel = EOS_ELobbyPermissionLevel::EOS_LPL_PUBLICADVERTISED; // (so that the code finds it)
		O.bPresenceEnabled = EOS_FALSE;
		O.bAllowInvites = EOS_FALSE;
		O.BucketId = "guns";
		O.bDisableHostMigration = EOS_TRUE; // the host gone = the room gone
		O.bEnableRTCRoom = EOS_FALSE;
		O.LobbyId = RoomId.Get();
		O.bEnableJoinById = EOS_FALSE;
		EOS_Lobby_CreateLobby(Lobby, &O, InternetPlayLocal::Tag(Try), [](const EOS_Lobby_CreateLobbyCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode))
			{
				return;
			}
			if (!IsCurrent(Info->ClientData))
			{
				if (Info->ResultCode == EOS_EResult::EOS_Success)
				{
					Self().CloseRoom(UTF8_TO_TCHAR(Info->LobbyId)); // it opened after the player had left
				}
				return;
			}
			if (Info->ResultCode == EOS_EResult::EOS_Success)
			{
				Self().Room = UTF8_TO_TCHAR(Info->LobbyId);
				Play().SetState(EState::Hosting);
				UE_LOG(LogInternetPlay, Display, TEXT("Hosting with code %s"), *Play().Code);
			}
			else if (Info->ResultCode == EOS_EResult::EOS_Lobby_LobbyAlreadyExists && Self().CodeTriesLeft > 0)
			{
				Self().OpenRoom();
			}
			else
			{
				Play().Fail(InternetPlayLocal::Words(Info->ResultCode));
			}
		});
	}

	/** One thing a room says about itself: OPEN = this version of the protocol if anybody may come in now, else 0. */
	static EOS_Lobby_AttributeData Number(const char* Key, int64 Value)
	{
		EOS_Lobby_AttributeData D = {};
		D.ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST;
		D.Key = Key;
		D.Value.AsInt64 = Value;
		D.ValueType = EOS_ELobbyAttributeType::EOS_AT_INT64;
		return D;
	}

	/** Host, open to anyone: map and wave into the room, so that others see them in their list. */
	void Tell()
	{
		const double Now = FPlatformTime::Seconds();
		const FString News = FString::Printf(TEXT("%d"), Play().bFree ? InternetRules::Protocol : 0) + TEXT("|") + Play().Game.ToText();
		if (!Play().bPublic || Room.IsEmpty() || News == Told || Now - ToldAt < InternetRules::TellEverySeconds)
		{
			return;
		}
		ToldAt = Now;
		const FTCHARToUTF8 RoomId(*Room);
		EOS_Lobby_UpdateLobbyModificationOptions O = {};
		O.ApiVersion = EOS_LOBBY_UPDATELOBBYMODIFICATION_API_LATEST;
		O.LocalUserId = Me;
		O.LobbyId = RoomId.Get();
		EOS_HLobbyModification Change = nullptr;
		if (EOS_Lobby_UpdateLobbyModification(Lobby, &O, &Change) != EOS_EResult::EOS_Success)
		{
			return;
		}
		const FTCHARToUTF8 Text(*Play().Game.ToText());
		EOS_Lobby_AttributeData About = {};
		About.ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST;
		About.Key = "GAME";
		About.Value.AsUtf8 = Text.Get();
		About.ValueType = EOS_ELobbyAttributeType::EOS_AT_STRING;
		const EOS_Lobby_AttributeData Open = Number("OPEN", Play().bFree ? InternetRules::Protocol : 0);
		for (const EOS_Lobby_AttributeData* D : { &Open, static_cast<const EOS_Lobby_AttributeData*>(&About) })
		{
			EOS_LobbyModification_AddAttributeOptions A = {};
			A.ApiVersion = EOS_LOBBYMODIFICATION_ADDATTRIBUTE_API_LATEST;
			A.Attribute = D;
			A.Visibility = EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC;
			EOS_LobbyModification_AddAttribute(Change, &A);
		}
		EOS_Lobby_UpdateLobbyOptions U = {};
		U.ApiVersion = EOS_LOBBY_UPDATELOBBY_API_LATEST;
		U.LobbyModificationHandle = Change;
		Told = News;
		EOS_Lobby_UpdateLobby(Lobby, &U, InternetPlayLocal::Tag(Try), [](const EOS_Lobby_UpdateLobbyCallbackInfo* Info)
		{
			if (EOS_EResult_IsOperationComplete(Info->ResultCode) && IsCurrent(Info->ClientData) && Info->ResultCode != EOS_EResult::EOS_Success && Info->ResultCode != EOS_EResult::EOS_NoChange)
			{
				Self().Told.Reset(); // once more, a little later
			}
		});
		EOS_LobbyModification_Release(Change);
	}

	/** The list of games open to anyone, every few seconds. */
	void LookRound()
	{
		const double Now = FPlatformTime::Seconds();
		if (bSearching ? Now - SearchedAt < InternetRules::StepSeconds : Now - SearchedAt < InternetRules::SearchEverySeconds)
		{
			return;
		}
		SearchedAt = Now;
		ReleaseSearch();
		EOS_Lobby_CreateLobbySearchOptions O = {};
		O.ApiVersion = EOS_LOBBY_CREATELOBBYSEARCH_API_LATEST;
		O.MaxResults = InternetRules::MaxFound;
		if (EOS_Lobby_CreateLobbySearch(Lobby, &O, &Search) != EOS_EResult::EOS_Success)
		{
			return;
		}
		const EOS_Lobby_AttributeData Open = Number("OPEN", InternetRules::Protocol);
		EOS_LobbySearch_SetParameterOptions P = {};
		P.ApiVersion = EOS_LOBBYSEARCH_SETPARAMETER_API_LATEST;
		P.Parameter = &Open;
		P.ComparisonOp = EOS_EComparisonOp::EOS_CO_EQUAL;
		EOS_LobbySearch_SetParameter(Search, &P);
		EOS_LobbySearch_FindOptions Find = {};
		Find.ApiVersion = EOS_LOBBYSEARCH_FIND_API_LATEST;
		Find.LocalUserId = Me;
		bSearching = true;
		EOS_LobbySearch_Find(Search, &Find, InternetPlayLocal::Tag(Try), [](const EOS_LobbySearch_FindCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode) || !IsCurrent(Info->ClientData) || Play().State != EState::Browsing)
			{
				return;
			}
			Self().bSearching = false;
			if (Info->ResultCode == EOS_EResult::EOS_Success || Info->ResultCode == EOS_EResult::EOS_NotFound)
			{
				Self().ReadFound();
			}
			else if (!Play().bSearched)
			{
				Play().PendingFail = InternetPlayLocal::Words(Info->ResultCode);
			}
		});
	}

	void ReadFound()
	{
		FInternetPlay& P = Play();
		P.bSearched = true;
		P.Games.Reset();
		Owners.Reset();
		EOS_LobbySearch_GetSearchResultCountOptions C = {};
		C.ApiVersion = EOS_LOBBYSEARCH_GETSEARCHRESULTCOUNT_API_LATEST;
		const uint32 Count = Search ? EOS_LobbySearch_GetSearchResultCount(Search, &C) : 0;
		for (uint32 i = 0; i < Count; ++i)
		{
			EOS_LobbySearch_CopySearchResultByIndexOptions O = {};
			O.ApiVersion = EOS_LOBBYSEARCH_COPYSEARCHRESULTBYINDEX_API_LATEST;
			O.LobbyIndex = i;
			EOS_HLobbyDetails Details = nullptr;
			if (EOS_LobbySearch_CopySearchResultByIndex(Search, &O, &Details) != EOS_EResult::EOS_Success)
			{
				continue;
			}
			EOS_LobbyDetails_GetLobbyOwnerOptions OwnerOptions = {};
			OwnerOptions.ApiVersion = EOS_LOBBYDETAILS_GETLOBBYOWNER_API_LATEST;
			const EOS_ProductUserId Owner = EOS_LobbyDetails_GetLobbyOwner(Details, &OwnerOptions);
			EOS_LobbyDetails_CopyAttributeByKeyOptions K = {};
			K.ApiVersion = EOS_LOBBYDETAILS_COPYATTRIBUTEBYKEY_API_LATEST;
			K.AttrKey = "GAME";
			EOS_Lobby_Attribute* About = nullptr;
			FOpenGame G;
			if (EOS_LobbyDetails_CopyAttributeByKey(Details, &K, &About) == EOS_EResult::EOS_Success && About)
			{
				if (Owner && Owner != Me && About->Data && About->Data->ValueType == EOS_ELobbyAttributeType::EOS_AT_STRING && FOpenGame::FromText(UTF8_TO_TCHAR(About->Data->Value.AsUtf8), G))
				{
					char Id[EOS_PRODUCTUSERID_MAX_LENGTH + 1];
					int32_t Len = sizeof(Id);
					if (EOS_ProductUserId_ToString(Owner, Id, &Len) == EOS_EResult::EOS_Success)
					{
						G.Key = UTF8_TO_TCHAR(Id);
						Owners.Add(G.Key, Owner);
						P.Games.Add(G);
					}
				}
				EOS_Lobby_Attribute_Release(About);
			}
			EOS_LobbyDetails_Release(Details);
		}
		ReleaseSearch();
	}

	void KnockAt(const FString& Key)
	{
		if (const EOS_ProductUserId* Owner = Owners.Find(Key))
		{
			UseRelay(FGameSettings::Get().bRelay);
			Knock(*Owner);
		}
	}

	void CloseRoom(const FString& Id)
	{
		const FTCHARToUTF8 RoomId(*Id);
		EOS_Lobby_DestroyLobbyOptions O = {};
		O.ApiVersion = EOS_LOBBY_DESTROYLOBBY_API_LATEST;
		O.LocalUserId = Me;
		O.LobbyId = RoomId.Get();
		EOS_Lobby_DestroyLobby(Lobby, &O, nullptr, [](const EOS_Lobby_DestroyLobbyCallbackInfo*) {});
	}

	void ReleaseSearch()
	{
		if (Search)
		{
			EOS_LobbySearch_Release(Search);
			Search = nullptr;
		}
	}

	void FindRoom()
	{
		ReleaseSearch();
		EOS_Lobby_CreateLobbySearchOptions O = {};
		O.ApiVersion = EOS_LOBBY_CREATELOBBYSEARCH_API_LATEST;
		O.MaxResults = 1;
		EOS_EResult R = EOS_Lobby_CreateLobbySearch(Lobby, &O, &Search);
		if (R == EOS_EResult::EOS_Success)
		{
			const FTCHARToUTF8 RoomId(*InternetRules::RoomId(Play().Code));
			EOS_LobbySearch_SetLobbyIdOptions Id = {};
			Id.ApiVersion = EOS_LOBBYSEARCH_SETLOBBYID_API_LATEST;
			Id.LobbyId = RoomId.Get();
			R = EOS_LobbySearch_SetLobbyId(Search, &Id);
		}
		if (R != EOS_EResult::EOS_Success)
		{
			Play().Fail(InternetPlayLocal::Words(R));
			return;
		}
		EOS_LobbySearch_FindOptions Find = {};
		Find.ApiVersion = EOS_LOBBYSEARCH_FIND_API_LATEST;
		Find.LocalUserId = Me;
		EOS_LobbySearch_Find(Search, &Find, InternetPlayLocal::Tag(Try), [](const EOS_LobbySearch_FindCallbackInfo* Info)
		{
			if (!EOS_EResult_IsOperationComplete(Info->ResultCode) || !IsCurrent(Info->ClientData))
			{
				return;
			}
			const EOS_ProductUserId Owner = Info->ResultCode == EOS_EResult::EOS_Success ? Self().FoundOwner() : nullptr;
			Self().ReleaseSearch();
			if (!Owner)
			{
				Play().Fail(InternetPlayLocal::Words(Info->ResultCode == EOS_EResult::EOS_Success ? EOS_EResult::EOS_NotFound : Info->ResultCode));
				return;
			}
			Self().Knock(Owner);
		});
	}

	EOS_ProductUserId FoundOwner() const
	{
		EOS_LobbySearch_CopySearchResultByIndexOptions O = {};
		O.ApiVersion = EOS_LOBBYSEARCH_COPYSEARCHRESULTBYINDEX_API_LATEST;
		EOS_HLobbyDetails Details = nullptr;
		if (!Search || EOS_LobbySearch_CopySearchResultByIndex(Search, &O, &Details) != EOS_EResult::EOS_Success)
		{
			return nullptr;
		}
		EOS_LobbyDetails_GetLobbyOwnerOptions OwnerOptions = {};
		OwnerOptions.ApiVersion = EOS_LOBBYDETAILS_GETLOBBYOWNER_API_LATEST;
		const EOS_ProductUserId Owner = EOS_LobbyDetails_GetLobbyOwner(Details, &OwnerOptions);
		EOS_LobbyDetails_Release(Details);
		return Owner;
	}

	// ---------------------------------------------------------------- phone to phone

	/** The joining phone asks the host to let it in; Established() follows. */
	void Knock(EOS_ProductUserId HostUser)
	{
		if (HostUser == Me || !AddPeer(HostUser))
		{
			Play().Fail(HostUser == Me ? TEXT("That is this phone's own game") : TEXT("Could not open a connection"));
			return;
		}
		KnockedAt = FPlatformTime::Seconds();
		if (Play().State != EState::Connecting)
		{
			Visit = FMath::Max(1u, GetTypeHash(FGuid::NewGuid()));
			Play().SetState(EState::Connecting);
		}
		SendTo(HostUser, InternetPlayLocal::HelloChannel, reinterpret_cast<const uint8*>(&Visit), sizeof(Visit), true);
	}

	/** No answer yet: once more from the start (the host may still be waiting for this phone's last connection). */
	void KnockAgain()
	{
		if (Peers.Num() > 0 && FPlatformTime::Seconds() - KnockedAt > InternetRules::KnockSeconds)
		{
			const EOS_ProductUserId HostUser = Peers[0].User;
			DropPeer(0); // (first: closing it mustn't look like the host's "no")
			CloseConnection(HostUser);
			Knock(HostUser);
		}
	}

	void Listen()
	{
		if (OnRequest != EOS_INVALID_NOTIFICATIONID)
		{
			return;
		}
		static const EOS_P2P_SocketId Id = InternetPlayLocal::SocketId();
		EOS_P2P_AddNotifyPeerConnectionRequestOptions Request = {};
		Request.ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONREQUEST_API_LATEST;
		Request.LocalUserId = Me;
		Request.SocketId = &Id;
		OnRequest = EOS_P2P_AddNotifyPeerConnectionRequest(P2P, &Request, nullptr, [](const EOS_P2P_OnIncomingConnectionRequestInfo* Info)
		{
			if (InternetPlayLocal::IsOurs(Info->SocketId))
			{
				Self().Requested(Info->RemoteUserId);
			}
		});
		EOS_P2P_AddNotifyPeerConnectionEstablishedOptions Established = {};
		Established.ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONESTABLISHED_API_LATEST;
		Established.LocalUserId = Me;
		Established.SocketId = &Id;
		OnEstablished = EOS_P2P_AddNotifyPeerConnectionEstablished(P2P, &Established, nullptr, [](const EOS_P2P_OnPeerConnectionEstablishedInfo* Info)
		{
			UE_LOG(LogInternetPlay, Display, TEXT("Connected (%s)"), Info->NetworkType == EOS_ENetworkConnectionType::EOS_NCT_RelayedConnection ? TEXT("over the relay") : TEXT("directly"));
			FInternetPlay& P = Play();
			if (!P.bHost && P.State == EState::Connecting && Self().FindPeer(Info->RemoteUserId) != INDEX_NONE)
			{
				P.SetState(EState::Joined);
				P.bAddressReady = true;
			}
		});
		EOS_P2P_AddNotifyPeerConnectionClosedOptions Closed = {};
		Closed.ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONCLOSED_API_LATEST;
		Closed.LocalUserId = Me;
		Closed.SocketId = &Id;
		OnClosed = EOS_P2P_AddNotifyPeerConnectionClosed(P2P, &Closed, nullptr, [](const EOS_P2P_OnRemoteConnectionClosedInfo* Info)
		{
			UE_LOG(LogInternetPlay, Display, TEXT("Connection closed (reason %d)"), int32(Info->Reason));
			Self().Gone(Info->RemoteUserId);
		});
		EOS_Connect_AddNotifyAuthExpirationOptions Expiring = {};
		Expiring.ApiVersion = EOS_CONNECT_ADDNOTIFYAUTHEXPIRATION_API_LATEST;
		OnExpiring = EOS_Connect_AddNotifyAuthExpiration(Connect, &Expiring, nullptr, [](const EOS_Connect_AuthExpirationCallbackInfo*)
		{
			Self().LoginWithDeviceId(); // (a login lasts about an hour)
		});
	}

	void Unlisten()
	{
		if (OnRequest != EOS_INVALID_NOTIFICATIONID)
		{
			EOS_P2P_RemoveNotifyPeerConnectionRequest(P2P, OnRequest);
			EOS_P2P_RemoveNotifyPeerConnectionEstablished(P2P, OnEstablished);
			EOS_P2P_RemoveNotifyPeerConnectionClosed(P2P, OnClosed);
			EOS_Connect_RemoveNotifyAuthExpiration(Connect, OnExpiring);
			OnRequest = OnEstablished = OnClosed = OnExpiring = EOS_INVALID_NOTIFICATIONID;
		}
	}

	int32 FindPeer(EOS_ProductUserId User) const
	{
		return Peers.IndexOfByPredicate([User](const FPeer& P) { return P.User == User; });
	}

	bool AddPeer(EOS_ProductUserId User)
	{
		FPeer P;
		P.User = User;
		P.Udp = MakeUnique<FLocalUdp>();
		if (!P.Udp->Open())
		{
			return false;
		}
		Play().ClosedPorts.Remove(P.Udp->GetPort()); // (the system may give an old number again)
		Peers.Add(MoveTemp(P));
		return true;
	}

	void DropPeer(int32 Index)
	{
		Play().ClosedPorts.AddUnique(Peers[Index].Udp->GetPort());
		Peers.RemoveAt(Index);
	}

	/** Host: somebody who has the code wants in. One friend at a time; the same one coming back takes the old place. */
	void Requested(EOS_ProductUserId User)
	{
		if (!Play().bHost || Play().State != EState::Hosting)
		{
			return;
		}
		if (const int32 Old = FindPeer(User); Old != INDEX_NONE)
		{
			DropPeer(Old);
		}
		const EOS_P2P_SocketId Id = InternetPlayLocal::SocketId();
		if (Peers.Num() > 0 || !AddPeer(User))
		{
			CloseConnection(User);
			return;
		}
		EOS_P2P_AcceptConnectionOptions O = {};
		O.ApiVersion = EOS_P2P_ACCEPTCONNECTION_API_LATEST;
		O.LocalUserId = Me;
		O.RemoteUserId = User;
		O.SocketId = &Id;
		EOS_P2P_AcceptConnection(P2P, &O);
	}

	void Gone(EOS_ProductUserId User)
	{
		const int32 Index = FindPeer(User);
		if (Index == INDEX_NONE)
		{
			return;
		}
		DropPeer(Index);
		FInternetPlay& P = Play();
		if (!P.bHost)
		{
			P.bLost = P.State == EState::Joined;
			P.PendingFail = (P.bLost ? TEXT("The connection to the host was lost") : TEXT("Could not reach the host's phone (or two are playing already)"));
		}
	}

	void CloseConnection(EOS_ProductUserId User)
	{
		const EOS_P2P_SocketId Id = InternetPlayLocal::SocketId();
		EOS_P2P_CloseConnectionOptions O = {};
		O.ApiVersion = EOS_P2P_CLOSECONNECTION_API_LATEST;
		O.LocalUserId = Me;
		O.RemoteUserId = User;
		O.SocketId = &Id;
		EOS_P2P_CloseConnection(P2P, &O);
	}

	void SendTo(EOS_ProductUserId User, uint8 Channel, const uint8* Data, int32 Size, bool bReliable)
	{
		const EOS_P2P_SocketId Id = InternetPlayLocal::SocketId();
		EOS_P2P_SendPacketOptions O = {};
		O.ApiVersion = EOS_P2P_SENDPACKET_API_LATEST;
		O.LocalUserId = Me;
		O.RemoteUserId = User;
		O.SocketId = &Id;
		O.Channel = Channel;
		O.DataLengthBytes = uint32(Size);
		O.Data = Data;
		O.bAllowDelayedDelivery = bReliable ? EOS_TRUE : EOS_FALSE;
		O.Reliability = bReliable ? EOS_EPacketReliability::EOS_PR_ReliableOrdered : EOS_EPacketReliability::EOS_PR_UnreliableUnordered;
		EOS_P2P_SendPacket(P2P, &O);
	}

	/** Both directions once: Unreal's packets out to the friend, the friend's in to Unreal. */
	void Pump()
	{
		uint8 Data[InternetRules::MaxPacket];
		for (FPeer& Peer : Peers)
		{
			int32 From = 0;
			while (const int32 Size = Peer.Udp->Receive(Data, sizeof(Data), From))
			{
				if (!Play().bHost)
				{
					ClientPort = From;
				}
				SendTo(Peer.User, InternetPlayLocal::GameChannel, Data, Size, false);
			}
		}
		for (;;)
		{
			EOS_P2P_ReceivePacketOptions O = {};
			O.ApiVersion = EOS_P2P_RECEIVEPACKET_API_LATEST;
			O.LocalUserId = Me;
			O.MaxDataSizeBytes = sizeof(Data);
			EOS_ProductUserId User = nullptr;
			EOS_P2P_SocketId Id = {};
			Id.ApiVersion = EOS_P2P_SOCKETID_API_LATEST;
			uint8 Channel = 0;
			uint32 Size = 0;
			if (EOS_P2P_ReceivePacket(P2P, &O, &User, &Id, &Channel, Data, &Size) != EOS_EResult::EOS_Success)
			{
				break;
			}
			const int32 Index = FindPeer(User);
			if (Channel == InternetPlayLocal::HelloChannel && Index != INDEX_NONE && Play().bHost && Size == sizeof(uint32))
			{
				uint32 Hello = 0;
				FMemory::Memcpy(&Hello, Data, sizeof(Hello));
				if (Peers[Index].Visit == 0 || Peers[Index].Visit == Hello)
				{
					Peers[Index].Visit = Hello; // (the hello may come after the game's first packets)
					continue;
				}
				// The friend's game was started anew, and EOS went on with the old connection: a new port, so that Unreal
				// sees a new player and lets the old one go at once (IsClosedPort).
				DropPeer(Index);
				if (AddPeer(User))
				{
					Peers.Last().Visit = Hello;
				}
			}
			else if (Channel == InternetPlayLocal::GameChannel && Index != INDEX_NONE)
			{
				Peers[Index].Udp->Send(Play().bHost ? Play().GamePort : ClientPort, Data, int32(Size));
			}
		}
	}

	/** Everything closed; the login stays for the next time. */
	void End()
	{
		if (!P2P)
		{
			return;
		}
		++Try;
		ReleaseSearch();
		bSearching = false;
		Owners.Reset();
		Told.Reset();
		if (Me)
		{
			Pump(); // (Unreal's own goodbye)
		}
		Unlisten();
		for (const FPeer& Peer : Peers)
		{
			CloseConnection(Peer.User);
		}
		Peers.Reset();
		ClientPort = 0;
		if (!Room.IsEmpty())
		{
			CloseRoom(Room);
			Room.Reset();
		}
	}
};

#else

struct FInternetPlay::FImpl
{
	int32 Try = 0;
	bool Start() { return false; }
	void Login() {}
	void KnockAgain() {}
	void KnockAt(const FString&) {}
	void LookRound() {}
	void Tell() {}
	void Pump() {}
	void End() {}
};

#endif // INTERNET_PLAY

FInternetPlay::FInternetPlay()
	: Impl(MakeUnique<FImpl>())
{
}

FInternetPlay::~FInternetPlay() = default;

FInternetPlay& FInternetPlay::Get()
{
	static FInternetPlay* Play = new FInternetPlay(); // (never deleted: EOS may already be gone when the game quits)
	return *Play;
}

bool FInternetPlay::IsAvailable()
{
#if INTERNET_PLAY
	return true;
#else
	return false;
#endif
}

void FInternetPlay::Begin(bool bInHost)
{
	Stop();
	Error.Reset();
	PendingFail.Reset();
	Code.Reset();
	bHost = bInHost;
	bLost = false;
	bAddressReady = false;
	bBrowse = bSearched = false;
	bFree = true;
	Games.Reset();
	ClosedPorts.Reset();
	SetState(EState::LoggingIn);
}

void FInternetPlay::Host(bool bInPublic)
{
	if (IsHosting())
	{
		return;
	}
	Begin(true);
	bPublic = bInPublic;
	if (!Impl->Start())
	{
		Fail(TEXT("Internet play is not available on this phone"));
		return;
	}
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FInternetPlay::Tick));
	Impl->Login();
}

void FInternetPlay::SetGame(const FOpenGame& InGame, bool bInFree)
{
	Game = InGame;
	bFree = bInFree;
}

void FInternetPlay::Browse()
{
	Begin(false);
	bBrowse = true;
	if (!Impl->Start())
	{
		Fail(TEXT("Internet play is not available on this phone"));
		return;
	}
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FInternetPlay::Tick));
	Impl->Login();
}

void FInternetPlay::JoinGame(const FString& Key)
{
	if (State == EState::Browsing)
	{
		Impl->KnockAt(Key);
	}
}

void FInternetPlay::Join(const FString& InCode)
{
	Begin(false);
	Code = InternetRules::Normalise(InCode);
	if (Code.IsEmpty())
	{
		Fail(FString::Printf(TEXT("The code has %d digits"), InternetRules::CodeDigits));
		return;
	}
	if (!Impl->Start())
	{
		Fail(TEXT("Internet play is not available on this phone"));
		return;
	}
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FInternetPlay::Tick));
	Impl->Login();
}

void FInternetPlay::Stop()
{
	if (State == EState::Off)
	{
		return;
	}
	State = EState::Off;
	bAddressReady = false;
	FTSTicker::RemoveTicker(Ticker);
	Ticker.Reset();
	Impl->End();
}

void FInternetPlay::Fail(const FString& Why)
{
	UE_LOG(LogInternetPlay, Warning, TEXT("%s"), *Why);
	Error = Why;
	bAddressReady = false;
	FTSTicker::RemoveTicker(Ticker);
	Ticker.Reset();
	SetState(EState::Failed);
	Impl->End();
}

void FInternetPlay::SetState(EState NewState)
{
	State = NewState;
	StateSince = FPlatformTime::Seconds();
}

bool FInternetPlay::Tick(float)
{
	if (!PendingFail.IsEmpty())
	{
		Fail(FString(MoveTemp(PendingFail)));
		return false;
	}
	const bool bWorking = State == EState::LoggingIn || State == EState::OpeningRoom || State == EState::Finding || State == EState::Connecting;
	if (bWorking && FPlatformTime::Seconds() - StateSince > (State == EState::Connecting ? InternetRules::ConnectSeconds : InternetRules::StepSeconds))
	{
		Fail(State == EState::Connecting ? TEXT("Could not reach the host's phone") : TEXT("No answer from the internet service"));
		return false;
	}
	if (State == EState::Connecting)
	{
		Impl->KnockAgain();
	}
	else if (State == EState::Browsing)
	{
		Impl->LookRound();
	}
	else if (State == EState::Hosting)
	{
		Impl->Tell();
	}
	if (State == EState::Hosting || State == EState::Connecting || State == EState::Joined)
	{
		Impl->Pump();
	}
	return true;
}

bool FInternetPlay::TakeJoinAddress(FString& OutAddress)
{
	if (!bAddressReady)
	{
		return false;
	}
	bAddressReady = false;
#if INTERNET_PLAY
	if (Impl->Peers.Num() > 0)
	{
		OutAddress = FString::Printf(TEXT("127.0.0.1:%d"), Impl->Peers[0].Udp->GetPort());
		return true;
	}
#endif
	return false;
}

bool FInternetPlay::TakeLost()
{
	const bool bWas = bLost;
	bLost = false;
	return bWas;
}

FString FInternetPlay::GetStatus() const
{
	switch (State)
	{
	case EState::LoggingIn:   return TEXT("Going online...");
	case EState::OpeningRoom: return TEXT("Getting a code...");
	case EState::Hosting:     return TEXT("Code: ") + InternetRules::Shown(Code);
	case EState::Browsing:    return bSearched ? FString() : FString(TEXT("Looking for games..."));
	case EState::Finding:     return TEXT("Looking for the game...");
	case EState::Connecting:  return TEXT("Connecting to the host's phone...");
	case EState::Joined:      return TEXT("Connected! Loading the map...");
	case EState::Failed:      return Error;
	default:                  return FString();
	}
}
