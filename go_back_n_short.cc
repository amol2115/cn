#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/seq-ts-header.h" 

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ShortGBN");

// --- 1. SENDER APP (Go-Back-N Logic) ---
class SenderApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_dest;
    uint32_t m_base = 0;      // Oldest unacknowledged packet
    uint32_t m_nextSeq = 0;   // Next packet to send
    uint32_t N = 4;           // Window Size
    EventId m_timer;
    bool m_timerRunning = false;

    SenderApp(Ptr<Socket> sock, Address dest) : m_socket(sock), m_dest(dest) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&SenderApp::Rx, this));
        Send();
    }

    void Send() {
        // Send while inside window limits
        while (m_nextSeq < m_base + N) {
            Ptr<Packet> p = Create<Packet>(1024);
            SeqTsHeader h; h.SetSeq(m_nextSeq);
            p->AddHeader(h);
            m_socket->SendTo(p, 0, m_dest);
            
            NS_LOG_INFO("Sent Data: " << m_nextSeq);
            
            if (!m_timerRunning) {
                m_timer = Simulator::Schedule(Seconds(1.0), &SenderApp::Timeout, this);
                m_timerRunning = true;
            }
            m_nextSeq++;
        }
    }

    void Timeout() {
        NS_LOG_INFO("Timeout! Going Back to: " << m_base);
        m_nextSeq = m_base; // Reset 'next' to 'base' (Go Back N)
        m_timerRunning = false;
        Send(); // Retransmit loop starts
    }

    void Rx(Ptr<Socket> s) {
        Ptr<Packet> p = s->Recv();
        SeqTsHeader h; p->RemoveHeader(h);
        uint32_t ack = h.GetSeq(); // ACK contains 'Next Expected Seq'

        if (ack > m_base) { // Cumulative ACK
            NS_LOG_INFO("Got Cumulative ACK: " << ack);
            m_base = ack; // Slide window
            if (m_base == m_nextSeq) {
                Simulator::Cancel(m_timer);
                m_timerRunning = false;
            } else {
                Simulator::Cancel(m_timer); // Restart timer for remaining packets
                m_timer = Simulator::Schedule(Seconds(1.0), &SenderApp::Timeout, this);
                m_timerRunning = true;
            }
            Send(); // Window moved, try sending more
        }
    }
};

// --- 2. RECEIVER APP ---
class ReceiverApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_src;
    uint32_t m_expected = 0;

    ReceiverApp(Ptr<Socket> sock, Address src) : m_socket(sock), m_src(src) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&ReceiverApp::Rx, this));
    }

    void Rx(Ptr<Socket> s) {
        Address from;
        Ptr<Packet> p = s->RecvFrom(from);
        SeqTsHeader h; p->RemoveHeader(h);
        
        if (h.GetSeq() == m_expected) {
            NS_LOG_INFO("Recv Expected: " << h.GetSeq());
            m_expected++;
        } else {
            NS_LOG_INFO("Discard! Expected: " << m_expected << " Got: " << h.GetSeq());
        }

        // Always send ACK for what we expect next (Cumulative)
        Ptr<Packet> ack = Create<Packet>(0);
        SeqTsHeader ackHeader; ackHeader.SetSeq(m_expected);
        ack->AddHeader(ackHeader);
        s->SendTo(ack, 0, from);
    }
};

// --- 3. MAIN (Standard N.C.S.I.A) ---
int main(int argc, char *argv[]) {
    LogComponentEnable("ShortGBN", LOG_LEVEL_INFO);
    
    NodeContainer n; n.Create(2);
    PointToPointHelper p2p; 
    p2p.SetDeviceAttribute("DataRate", StringValue("5Mbps"));
    p2p.SetChannelAttribute("Delay", StringValue("2ms"));
    NetDeviceContainer d = p2p.Install(n);

    InternetStackHelper stack; stack.Install(n);
    Ipv4AddressHelper ipv4; ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer i = ipv4.Assign(d);

    Ptr<Socket> srcSock = Socket::CreateSocket(n.Get(0), TypeId::LookupByName("ns3::UdpSocketFactory"));
    Ptr<Socket> dstSock = Socket::CreateSocket(n.Get(1), TypeId::LookupByName("ns3::UdpSocketFactory"));
    InetSocketAddress dstAddr(i.GetAddress(1), 8888);
    dstSock->Bind(dstAddr);

    Ptr<SenderApp> sender = CreateObject<SenderApp>(srcSock, dstAddr);
    n.Get(0)->AddApplication(sender);
    sender->SetStartTime(Seconds(1.0));

    Ptr<ReceiverApp> receiver = CreateObject<ReceiverApp>(dstSock, i.GetAddress(0));
    n.Get(1)->AddApplication(receiver);
    receiver->SetStartTime(Seconds(0.0));

    Simulator::Run();
    Simulator::Destroy();
    return 0;
}
