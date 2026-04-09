#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/tcp-socket-base.h"
#include "tutorial-app.h"
#include <fstream>


using namespace ns3;


NS_LOG_COMPONENT_DEFINE("ScenarioCFinal");


std::ofstream rttFile;


void RttTracer(Time oldVal, Time newVal)
{
   if (rttFile.is_open()) {
       rttFile << Simulator::Now().GetSeconds() << "\t" << newVal.GetSeconds() << std::endl;
       rttFile.flush();
   }
}


static Ptr<PointToPointChannel> g_lbChannel;
static bool g_linkInOutage = false;


void WcdmaDelayVariation()
{
   if (!g_linkInOutage) {
       double delayMs = 100.0 + (rand() % 400);
       g_lbChannel->SetAttribute("Delay", TimeValue(MilliSeconds(delayMs)));
   }
   Simulator::Schedule(Seconds(0.5), &WcdmaDelayVariation);
}


void RestoreLink(Ptr<NetDevice> device)
{
   g_linkInOutage = false;
   g_lbChannel->SetAttribute("Delay", TimeValue(MilliSeconds(200.0)));


   Ptr<RateErrorModel> em = CreateObject<RateErrorModel>();
   em->SetAttribute("ErrorRate", DoubleValue(0.0));
   em->SetAttribute("ErrorUnit", StringValue("ERROR_UNIT_PACKET"));
   device->SetAttribute("ReceiveErrorModel", PointerValue(em));


   NS_LOG_UNCOND("Time " << Simulator::Now().GetSeconds() << "s: LINK RESTORED");
}


void ScheduleOutage(Ptr<NetDevice> device, double durationSec, double periodSec)
{
   g_linkInOutage = true;


   Ptr<RateErrorModel> em = CreateObject<RateErrorModel>();
   em->SetAttribute("ErrorRate", DoubleValue(1.0));
   em->SetAttribute("ErrorUnit", StringValue("ERROR_UNIT_PACKET"));
   device->SetAttribute("ReceiveErrorModel", PointerValue(em));


   NS_LOG_UNCOND("Time " << Simulator::Now().GetSeconds()
                 << "s: LINK DOWN for " << durationSec << "s");


   Simulator::Schedule(Seconds(durationSec), &RestoreLink, device);


   Simulator::Schedule(Seconds(periodSec), &ScheduleOutage, device, durationSec, periodSec);
}


int main(int argc, char *argv[])
{
   double   outageDuration = 1.0;   // d: 0.5–3.0 s
   double   outagePeriod   = 50.0;  // PB: 50 s (paper fixed value)
   uint32_t bottleneckRate = 384;   // kbps: 64 or 384
   uint32_t simTime        = 200;


   CommandLine cmd;
   cmd.AddValue("d",      "Outage duration (s), 0.5–3.0", outageDuration);
   cmd.AddValue("period", "Outage period PB (s)",          outagePeriod);
   cmd.AddValue("rate",   "Bottleneck rate kbps (64|384)", bottleneckRate);
   cmd.AddValue("time",   "Simulation time (s)",           simTime);
   cmd.Parse(argc, argv);


   rttFile.open("scratch/scenarioC_rtt.dat", std::ios::out);
   rttFile << "# Time(s)\tRTT(s)" << std::endl;


   Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpNewReno"));
   Config::SetDefault("ns3::TcpSocket::InitialCwnd", UintegerValue(1));
   Config::SetDefault("ns3::TcpSocket::RcvBufSize", UintegerValue(65535));


   NodeContainer nodes;
   nodes.Create(4); // S1, Router1, Router2, R1


   PointToPointHelper L1_L2, LB;


   L1_L2.SetDeviceAttribute("DataRate", StringValue("10Mbps"));
   L1_L2.SetChannelAttribute("Delay",   StringValue("50ms"));


   LB.SetDeviceAttribute("DataRate",
       StringValue(std::to_string(bottleneckRate) + "kbps"));
   LB.SetChannelAttribute("Delay", StringValue("200ms"));


   NetDeviceContainer devL1 = L1_L2.Install(nodes.Get(0), nodes.Get(1));
   NetDeviceContainer devL2 = L1_L2.Install(nodes.Get(1), nodes.Get(2));
   NetDeviceContainer devLB = LB.Install(nodes.Get(2), nodes.Get(3));


   InternetStackHelper stack;
   stack.InstallAll();


   uint32_t bdpBytes = (bottleneckRate * 1000 / 8) * 1;  // 1 second worth
   std::string queueSize = std::to_string(bdpBytes) + "B";


   TrafficControlHelper tch;
   tch.SetRootQueueDisc("ns3::FifoQueueDisc",
       "MaxSize", QueueSizeValue(QueueSize(queueSize)));
   tch.Install(devLB.Get(0));


   Ipv4AddressHelper address;
   address.SetBase("10.1.1.0", "255.255.255.252"); address.Assign(devL1);
   address.SetBase("10.1.2.0", "255.255.255.252"); address.Assign(devL2);
   address.SetBase("10.1.3.0", "255.255.255.252");
   Ipv4InterfaceContainer ifLB = address.Assign(devLB);


   Ipv4GlobalRoutingHelper::PopulateRoutingTables();


   uint16_t port = 8080;
   PacketSinkHelper sink("ns3::TcpSocketFactory",
       InetSocketAddress(Ipv4Address::GetAny(), port));
   sink.Install(nodes.Get(3)).Start(Seconds(0.0));


   Ptr<Socket> ns3TcpSocket = Socket::CreateSocket(nodes.Get(0),
                                                   TcpSocketFactory::GetTypeId());
   ns3TcpSocket->TraceConnectWithoutContext("RTT", MakeCallback(&RttTracer));


   Ptr<TutorialApp> app = CreateObject<TutorialApp>();
   app->Setup(ns3TcpSocket,
              InetSocketAddress(ifLB.GetAddress(1), port),
              1040, 100000, DataRate("1Mbps"));
   nodes.Get(0)->AddApplication(app);
   app->SetStartTime(Seconds(1.0));


   g_lbChannel = DynamicCast<PointToPointChannel>(devLB.Get(0)->GetChannel());


   Simulator::Schedule(Seconds(1.1), &WcdmaDelayVariation);


   Simulator::Schedule(Seconds(outagePeriod),
                       &ScheduleOutage, devLB.Get(1), outageDuration, outagePeriod);


   Simulator::Stop(Seconds(simTime));
   Simulator::Run();
   rttFile.close();
   Simulator::Destroy();


   return 0;
}


// set title "RTT vs Simulation time"
//     set xlabel "Time (seconds)"
//     set ylabel "RTT Value (seconds)"
//     set grid
//     set terminal png size 800,600
//     set output "scratch/rtt_scenarioC.png"
//     plot "scratch/scenarioC_rtt.dat" using 1:2 with linespoints ls 1 title "Standard TCP RTT"