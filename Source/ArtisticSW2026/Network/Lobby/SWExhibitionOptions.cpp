#include "Network/Lobby/SWExhibitionOptions.h"

#include "Misc/Parse.h"
#include "Network/Lobby/SWRoomCode.h"

namespace
{
bool IsExhibitionAddress(const FString& Address, bool bPublic)
{
	if (Address == TEXT("127.0.0.1")) return true;
	if (Address.Len() < 7 || Address.Len() > 15) return false;

	TArray<FString> Parts;
	Address.ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 4) return false;

	// Require canonical decimal octets before passing the address to Unreal travel.
	for (const FString& Part : Parts)
	{
		if (Part.IsEmpty() || Part.Len() > 3 || (Part.Len() > 1 && Part[0] == TEXT('0'))) return false;
		for (TCHAR Digit : Part)
		{
			if (Digit < TEXT('0') || Digit > TEXT('9')) return false;
		}
		if (FCString::Atoi(*Part) > 255) return false;
	}

	if (bPublic)
	{
		uint8 Octets[4];
		return FSWRoomCode::ParsePublicIPv4(Address, Octets);
	}

	const int32 Second = FCString::Atoi(*Parts[1]);
	return Parts[0] == TEXT("10")
		|| (Parts[0] == TEXT("172") && Second >= 16 && Second <= 31)
		|| (Parts[0] == TEXT("192") && Second == 168);
}
}

FSWExhibitionOptions FSWExhibitionOptions::Parse(const TCHAR* CommandLine)
{
	FSWExhibitionOptions Options;
	int32 RoleCount = 0;
	bool bHostRequested = false;
	FString Address;
	FString Token;
	while (CommandLine && *CommandLine)
	{
		FParse::Token(CommandLine, Token, false);
		if (Token == TEXT("-Exhibition"))
		{
			Options.bEnabled = true;
		}
		else if (Token == TEXT("-Host") || Token.StartsWith(TEXT("-Host=")))
		{
			++RoleCount;
			bHostRequested = Token == TEXT("-Host");
		}
		else if (Token == TEXT("-LocalClient") || Token.StartsWith(TEXT("-LocalClient=")))
		{
			++RoleCount;
			Options.bLocalClient = true;
			Address = Token == TEXT("-LocalClient") ? TEXT("127.0.0.1") : TEXT("");
		}
		else if (Token == TEXT("-RemoteClient") || Token.StartsWith(TEXT("-RemoteClient=")))
		{
			++RoleCount;
			Options.bRemoteClient = true;
			Address = Token.Mid(14);
		}
		else if (Token == TEXT("-Join") || Token.StartsWith(TEXT("-Join=")))
		{
			++RoleCount;
			Address = Token.Mid(6);
		}
	}

	if (!Options.bEnabled) return Options;
	if (RoleCount != 1)
	{
		Options.Error = TEXT("전시 실행 역할을 하나만 지정하세요.");
	}
	else if (bHostRequested)
	{
		Options.bHost = true;
	}
	else if (IsExhibitionAddress(Address, Options.bRemoteClient))
	{
		Options.JoinAddress = MoveTemp(Address);
	}
	else if (Options.bLocalClient || Options.bRemoteClient)
	{
		Options.Error = TEXT("서버 PC에서는 -LocalClient, 외부에서는 -RemoteClient=공인IPv4 형식으로 실행하세요.");
	}
	else
	{
		Options.Error = TEXT("호스트는 -Host를 사용하세요. 참가자는 -Join= 뒤에 호스트의 사설 IPv4 주소 또는 127.0.0.1을 입력하세요.");
	}
	return Options;
}
