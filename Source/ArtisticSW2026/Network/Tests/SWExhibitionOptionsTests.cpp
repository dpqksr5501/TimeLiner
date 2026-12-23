#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Network/Lobby/SWExhibitionOptions.h"
#include "Network/Lobby/SWRoomCode.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWExhibitionOptionsTest,
	"ArtisticSW.Connection.ExhibitionOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWExhibitionOptionsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Args : {TEXT(""), TEXT("-Host"), TEXT("-Join=10.0.0.1"), TEXT("-ExhibitionTest -Host")})
	{
		const FSWExhibitionOptions Online = FSWExhibitionOptions::Parse(Args);
		TestTrue(Args, !Online.bEnabled && !Online.bHost && Online.JoinAddress.IsEmpty() && Online.Error.IsEmpty());
	}

	const auto Local = FSWExhibitionOptions::Parse(TEXT("-Exhibition -LocalClient"));
	TestTrue(TEXT("Local seat connects via loopback"), Local.bLocalClient && !Local.bHost && Local.Error.IsEmpty() && Local.JoinAddress == TEXT("127.0.0.1"));
	const auto Remote = FSWExhibitionOptions::Parse(TEXT("-Exhibition -RemoteClient=8.8.8.8"));
	TestTrue(TEXT("Remote client accepts canonical public IPv4"), Remote.bRemoteClient && !Remote.bHost && Remote.Error.IsEmpty() && Remote.JoinAddress == TEXT("8.8.8.8"));
	for (const TCHAR* Bad : {TEXT("-LocalClient=8.8.8.8"), TEXT("-LocalClient -Host"), TEXT("-LocalClient -RemoteClient=8.8.8.8"),
		TEXT("-RemoteClient="), TEXT("-RemoteClient=192.168.0.1"), TEXT("-RemoteClient=8.8.8.8?listen"),
		TEXT("-RemoteClient=8.8.8.8:7777"), TEXT("-RemoteClient=08.8.8.8"), TEXT("-RemoteClient=224.0.0.1")})
	{
		const auto Result = FSWExhibitionOptions::Parse(*FString::Printf(TEXT("-Exhibition %s"), Bad));
		TestTrue(Bad, !Result.Error.IsEmpty() && Result.JoinAddress.IsEmpty());
	}

	const FSWExhibitionOptions Host = FSWExhibitionOptions::Parse(TEXT("-Host -game -Exhibition"));
	TestTrue(TEXT("Host only"), Host.bEnabled && Host.bHost && Host.JoinAddress.IsEmpty() && Host.Error.IsEmpty());

	for (const TCHAR* IP : {TEXT("10.1.2.3"), TEXT("172.16.0.1"), TEXT("172.31.255.1"), TEXT("192.168.0.10"), TEXT("127.0.0.1")})
	{
		const FSWExhibitionOptions Join = FSWExhibitionOptions::Parse(*FString::Printf(TEXT("-Exhibition -Join=%s -log"), IP));
		TestTrue(IP, Join.bEnabled && !Join.bHost && Join.Error.IsEmpty() && Join.JoinAddress == IP);
	}

	for (const TCHAR* Args : {
		TEXT(""), TEXT("-Host -Join=10.0.0.1"), TEXT("-Host -Join="), TEXT("-Host -Host"), TEXT("-Host=true"),
		TEXT("-Join=10.0.0.1 -Join=10.0.0.2"), TEXT("-Join"), TEXT("-Join="), TEXT("-Join=8.8.8.8"),
		TEXT("-Join=172.15.0.1"), TEXT("-Join=172.32.0.1"), TEXT("-Join=127.0.0.2"), TEXT("-Join=10.0.0.256"),
		TEXT("-Join=10.0.0"), TEXT("-Join=10..0.1"), TEXT("-Join=10.01.0.1"), TEXT("-Join=10.0.0.1:7777"),
		TEXT("-Join=10.0.0.1?listen"), TEXT("-Join=10.0.0.1/Map"), TEXT("-Join=10.0.0.1#x")})
	{
		const FSWExhibitionOptions Invalid = FSWExhibitionOptions::Parse(*FString::Printf(TEXT("-Exhibition %s"), Args));
		TestTrue(Args, Invalid.bEnabled && !Invalid.bHost && Invalid.JoinAddress.IsEmpty() && !Invalid.Error.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWPublicRoomCodeTest,
	"ArtisticSW.Connection.PublicRoomCode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWPublicRoomCodeTest::RunTest(const FString& Parameters)
{
	FString Code;
	TestTrue(TEXT("Encode public address"), FSWRoomCode::Encode(TEXT("8.8.8.8"), 7777, Code));
	TestEqual(TEXT("Version one room code"), Code, FString(TEXT("AEEAQ-CAIDZ-QTMWI")));
	FString Address;
	uint16 Port = 0;
	TestTrue(TEXT("Decode existing code"), FSWRoomCode::Decode(TEXT("aeeaq caidz qtmwi"), Address, Port));
	TestEqual(TEXT("Address"), Address, FString(TEXT("8.8.8.8")));
	TestEqual(TEXT("Port"), Port, uint16(7777));
	for (const TCHAR* IP : {TEXT("10.1.2.3"), TEXT("172.16.0.1"), TEXT("192.168.0.10"), TEXT("127.0.0.1")})
	{
		TestFalse(IP, FSWRoomCode::Encode(IP, 7777, Code));
	}
	return true;
}

#endif
