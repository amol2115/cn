#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/seq-ts-header.h" // Built-in Sequence Header
#include "ns3/netanim-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ShortSAW");

// --- 1. SENDER APP ---
class SenderApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_dest;
    uint32_t m_seq = 0;
    EventId m_timer;
    bool m_waiting = false;

    SenderApp(Ptr<Socket> sock, Address dest) : m_socket(sock), m_dest(dest) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&SenderApp::Rx, this));
        Send();
    }

    void Send() {
        if (m_waiting) return; 
        Ptr<Packet> p = Create<Packet>(1024); // 1KB Data
        SeqTsHeader h; h.SetSeq(m_seq);
        p->AddHeader(h);
        m_socket->SendTo(p, 0, m_dest);
        m_waiting = true;
        m_timer = Simulator::Schedule(Seconds(1.0), &SenderApp::Timeout, this); // 1s Timeout
    }

    void Timeout() {
        NS_LOG_INFO("Timeout! Resending Seq: " << m_seq);
        m_waiting = false;
        Send();
    }

    void Rx(Ptr<Socket> s) {
        Ptr<Packet> p = s->Recv();
        SeqTsHeader h; p->RemoveHeader(h);
        if (h.GetSeq() == m_seq) { // Valid ACK
            NS_LOG_INFO("Got ACK: " << m_seq);
            Simulator::Cancel(m_timer);
            m_waiting = false;
            m_seq++;
            Simulator::Schedule(Seconds(0.5), &SenderApp::Send, this); // Next packet in 0.5s
        }
    }
};

// --- 2. RECEIVER APP ---
class ReceiverApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_src;
    uint32_t m_exp = 0;

    ReceiverApp(Ptr<Socket> sock, Address src) : m_socket(sock), m_src(src) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&ReceiverApp::Rx, this));
    }

    void Rx(Ptr<Socket> s) {
        Address from;
        Ptr<Packet> p = s->RecvFrom(from);
        SeqTsHeader h; p->RemoveHeader(h);
        
        NS_LOG_INFO("Recv Data: " << h.GetSeq());
        if (h.GetSeq() == m_exp) m_exp++; // Only increment if expected

        // Send ACK
        Ptr<Packet> ack = Create<Packet>(0); // Empty ACK
        SeqTsHeader ackHeader; ackHeader.SetSeq(h.GetSeq());
        ack->AddHeader(ackHeader);
        s->SendTo(ack, 0, from);
    }
};

// --- 3. MAIN ---
int main(int argc, char *argv[]) {
    LogComponentEnable("ShortSAW", LOG_LEVEL_INFO);
    
    NodeContainer n; n.Create(2);
    PointToPointHelper p2p; 
    p2p.SetDeviceAttribute("DataRate", StringValue("5Mbps"));
    p2p.SetChannelAttribute("Delay", StringValue("2ms"));
    NetDeviceContainer d = p2p.Install(n);

    InternetStackHelper stack; stack.Install(n);
    Ipv4AddressHelper ipv4; ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer i = ipv4.Assign(d);

    // Socket Setup
    Ptr<Socket> srcSock = Socket::CreateSocket(n.Get(0), TypeId::LookupByName("ns3::UdpSocketFactory"));
    Ptr<Socket> dstSock = Socket::CreateSocket(n.Get(1), TypeId::LookupByName("ns3::UdpSocketFactory"));
    InetSocketAddress dstAddr(i.GetAddress(1), 8888);
    dstSock->Bind(dstAddr);

    // Install Apps
    Ptr<SenderApp> sender = CreateObject<SenderApp>(srcSock, dstAddr);
    n.Get(0)->AddApplication(sender);
    sender->SetStartTime(Seconds(1.0));
    sender->SetStopTime(Seconds(9.0));

    Ptr<ReceiverApp> receiver = CreateObject<ReceiverApp>(dstSock, i.GetAddress(0));
    n.Get(1)->AddApplication(receiver);
    receiver->SetStartTime(Seconds(0.0));
    receiver->SetStopTime(Seconds(10.0));

    AnimationInterface anim("short-saw.xml");
    anim.SetConstantPosition(n.Get(0), 10, 20);
    anim.SetConstantPosition(n.Get(1), 50, 20);

    Simulator::Stop(Seconds(10.0));
    Simulator::Run();
    Simulator::Destroy();
    return 0;
}
