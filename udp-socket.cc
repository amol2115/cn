// Filename: scratch/udp-client-server-netanim.cc

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/netanim-module.h" 

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("UdpClientServerExample");

int main(int argc, char *argv[])
{
    // Enable logging
    LogComponentEnable("UdpClientServerExample", LOG_LEVEL_INFO);
    LogComponentEnable("PacketSink", LOG_LEVEL_INFO);
    LogComponentEnable("OnOffApplication", LOG_LEVEL_INFO);

    // Create two nodes: client (node 0) and server (node 1)
    NodeContainer nodes;
    nodes.Create(2);

    // Create point-to-point channel
    PointToPointHelper pointToPoint;
    pointToPoint.SetDeviceAttribute("DataRate", StringValue("5Mbps"));
    pointToPoint.SetChannelAttribute("Delay", StringValue("2ms"));

    NetDeviceContainer devices = pointToPoint.Install(nodes);

    // Install Internet stack
    InternetStackHelper stack;
    stack.Install(nodes);

    // Assign IP addresses
    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);

    // Server listens on this port
    uint16_t port = 5566;

    // --- CHANGE 1: SERVER SETUP -----------------------------------------
    Address serverAddress(InetSocketAddress(interfaces.GetAddress(1), port));
    
    // Original TCP Code:
    // PacketSinkHelper packetSinkHelper("ns3::TcpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    
    // New UDP Code:
    PacketSinkHelper packetSinkHelper("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    // --------------------------------------------------------------------

    ApplicationContainer serverApp = packetSinkHelper.Install(nodes.Get(1));
    serverApp.Start(Seconds(1.0));
    serverApp.Stop(Seconds(10.0));

    // --- CHANGE 2: CLIENT SETUP -----------------------------------------
    // Original TCP Code:
    // OnOffHelper clientHelper("ns3::TcpSocketFactory", serverAddress);

    // New UDP Code:
    OnOffHelper clientHelper("ns3::UdpSocketFactory", serverAddress);
    // --------------------------------------------------------------------

    clientHelper.SetAttribute("DataRate", StringValue("2Mbps"));
    clientHelper.SetAttribute("PacketSize", UintegerValue(1024));
    ApplicationContainer clientApp = clientHelper.Install(nodes.Get(0));
    clientApp.Start(Seconds(2.0));
    clientApp.Stop(Seconds(9.0));

    // Enable PCAP tracing (Renamed file to udp_...)
    // pointToPoint.EnablePcapAll("tcp_client_server"); 
    pointToPoint.EnablePcapAll("udp_client_server");

    // NetAnim setup (Renamed file to udp_...)
    // AnimationInterface anim("tcp_client_server.xml");
    AnimationInterface anim("udp_client_server.xml");
    
    anim.SetConstantPosition(nodes.Get(0), 10, 20); 
    anim.SetConstantPosition(nodes.Get(1), 50, 20); 

    Simulator::Run();
    Simulator::Destroy();

    return 0;
}
