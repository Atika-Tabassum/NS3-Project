#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include <fstream>


using namespace ns3;


NS_LOG_COMPONENT_DEFINE("ScenarioBFinal");


std::ofstream rttFile;


void RttTrace(std::string context, Time oldVal, Time newVal)
{
   if (rttFile.is_open())
   {
       rttFile << Simulator::Now().GetSeconds() << "\t" << newVal.GetSeconds() << std::endl;
       rttFile.flush();
   }
}


void ChangeDelay(Ptr<PointToPointChannel> channel)
{
   double newDelay = 100 + (rand() % 2000); // 100ms to 2100ms
   channel->SetAttribute("Delay", TimeValue(MilliSeconds(newDelay)));
   Simulator::Schedule(Seconds(0.5), &ChangeDelay, channel);
}


int main(int argc, char *argv[])
{
   uint32_t bottleneckRate = 384;
   uint32_t simTime = 400;


   rttFile.open("scratch/scenarioB_rtt.dat", std::ios::out);
   rttFile << "# Time(s)\tRTT(s)" << std::endl;


   Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpNewReno"));
   Config::SetDefault("ns3::TcpSocket::InitialCwnd", UintegerValue(1));
   Config::SetDefault("ns3::TcpSocketBase::Timestamp", BooleanValue(true));


   NodeContainer nodes;
   nodes.Create(4);
   Ptr<Node> S1 = nodes.Get(0);
   Ptr<Node> R1 = nodes.Get(1);
   Ptr<Node> R2 = nodes.Get(2);
   Ptr<Node> Dest = nodes.Get(3);


   PointToPointHelper wired;
   wired.SetDeviceAttribute("DataRate", StringValue("10Mbps"));
   wired.SetChannelAttribute("Delay", StringValue("10ms"));
  
   wired.Install(S1, R1);
   wired.Install(R1, R2);


   PointToPointHelper bottleneck;
   bottleneck.SetDeviceAttribute("DataRate", StringValue(std::to_string(bottleneckRate) + "kbps"));
   bottleneck.SetChannelAttribute("Delay", StringValue("100ms"));
   NetDeviceContainer devLB = bottleneck.Install(R2, Dest);


   InternetStackHelper stack;
   stack.InstallAll();




   Ptr<PointToPointChannel> channel =
   DynamicCast<PointToPointChannel>(devLB.Get(0)->GetChannel());


   Simulator::Schedule(Seconds(0.1), &ChangeDelay, channel);


   TrafficControlHelper tch;
   tch.SetRootQueueDisc("ns3::FifoQueueDisc", "MaxSize", QueueSizeValue(QueueSize("10KB")));
   tch.Install(devLB.Get(0));


   Ipv4AddressHelper address;
   address.SetBase("10.1.1.0", "255.255.255.252");
   address.Assign(wired.Install(S1, R1));
   address.SetBase("10.1.2.0", "255.255.255.252");
   address.Assign(wired.Install(R1, R2));
   address.SetBase("10.1.3.0", "255.255.255.252");
   Ipv4InterfaceContainer ifLB = address.Assign(devLB);


   Ipv4GlobalRoutingHelper::PopulateRoutingTables();


   uint16_t port = 8080;
   PacketSinkHelper sink("ns3::TcpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
   sink.Install(Dest).Start(Seconds(0.0));


   BulkSendHelper source("ns3::TcpSocketFactory", InetSocketAddress(ifLB.GetAddress(1), port));
   source.SetAttribute("MaxBytes", UintegerValue(0));
   source.Install(S1).Start(Seconds(0.0));


   Simulator::Schedule(Seconds(0.01), []() {
   Config::Connect("/NodeList/0/$ns3::TcpL4Protocol/SocketList/0/RTT",
                   MakeCallback(&RttTrace));
   });


   Simulator::Stop(Seconds(simTime));
   Simulator::Run();
   rttFile.close();
   Simulator::Destroy();


   return 0;
}


// set terminal png size 1000,600
// set output "scratch/scenarioB.png"


// set title "Typical RTT Pattern - Scenario B"
// set xlabel "Simulation Time [s]"
// set ylabel "RTT [s]"
// set grid


// plot "scratch/scenarioB_rtt.dat" using 1:2 with lines lw 2 title "RTT"
