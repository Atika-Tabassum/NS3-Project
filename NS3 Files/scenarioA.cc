#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/tcp-socket-base.h"
#include "tutorial-app.h"
#include "ns3/rtt-estimator-ph.h"
#include <fstream>
#include <vector>




using namespace ns3;








NS_LOG_COMPONENT_DEFINE("ScenarioAFinalMixed");




std::ofstream rttFile;




void RttTracer(Time oldVal, Time newVal)
{
  rttFile << Simulator::Now().GetSeconds() << "\t" << newVal.GetSeconds() << std::endl;
}




int main(int argc, char *argv[])
{
  uint32_t nLeaf = 200;  
  uint32_t simTime = 150;




  rttFile.open("scratch/scenario_a_mixed.dat", std::ios::out);
  rttFile << "# Time(s)\tRTT(s)" << std::endl;




  // Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType", TypeIdValue(RttMeanDeviation::GetTypeId()));
  Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpNewReno"));
  Config::SetDefault("ns3::TcpSocket::InitialCwnd", UintegerValue(1));




  NodeContainer routers, leftLeaves, rightLeaves;
  routers.Create(2);
  leftLeaves.Create(nLeaf);
  rightLeaves.Create(nLeaf);




  PointToPointHelper bottleneck, leafLink;
  bottleneck.SetDeviceAttribute("DataRate", StringValue("1.5Mbps"));
  bottleneck.SetChannelAttribute("Delay", StringValue("50ms"));
  leafLink.SetDeviceAttribute("DataRate", StringValue("3Mbps"));
  leafLink.SetChannelAttribute("Delay", StringValue("50ms"));




  NetDeviceContainer routerDevices = bottleneck.Install(routers.Get(0), routers.Get(1));
  std::vector<NetDeviceContainer> leftLeafLinks(nLeaf);
  std::vector<NetDeviceContainer> rightLeafLinks(nLeaf);




  for (uint32_t i = 0; i < nLeaf; ++i) {
      leftLeafLinks[i] = leafLink.Install(leftLeaves.Get(i), routers.Get(0));
      rightLeafLinks[i] = leafLink.Install(rightLeaves.Get(i), routers.Get(1));
  }




  InternetStackHelper stack;
  stack.InstallAll();




  TrafficControlHelper tch;
  tch.SetRootQueueDisc("ns3::RedQueueDisc",
                       "MinTh", DoubleValue(30),
                       "MaxTh", DoubleValue(100),
                       "QW", DoubleValue(0.002),
                       "LInterm", DoubleValue(10),
                       "Gentle", BooleanValue(true));
  tch.Install(routerDevices);




  Ipv4AddressHelper address;
  address.SetBase("10.1.1.0", "255.255.255.252");
  address.Assign(routerDevices);




  for (uint32_t i = 0; i < nLeaf; ++i) {
      std::ostringstream ossL, ossR;
      ossL << "10.2." << i + 1 << ".0";
      address.SetBase(ossL.str().c_str(), "255.255.255.0");
      address.Assign(leftLeafLinks[i]);
      ossR << "10.3." << i + 1 << ".0";
      address.SetBase(ossR.str().c_str(), "255.255.255.0");
      address.Assign(rightLeafLinks[i]);
  }




  Ipv4GlobalRoutingHelper::PopulateRoutingTables();




  Ptr<UniformRandomVariable> uv = CreateObject<UniformRandomVariable>();
  uint16_t portBase = 8080;




  for (uint32_t i = 0; i < nLeaf; ++i) {
      uint16_t port = portBase + i;
      PacketSinkHelper sinkHelper("ns3::TcpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
      sinkHelper.Install(rightLeaves.Get(i)).Start(Seconds(0.0));
     
      bool usePH = (i >= nLeaf / 2);


       if (usePH) {
           Config::Set("/NodeList/" + std::to_string(leftLeaves.Get(i)->GetId()) +
                       "/$ns3::TcpL4Protocol/RttEstimatorType",
                       TypeIdValue(RttPeakHopper::GetTypeId()));
       } else {
           Config::Set("/NodeList/" + std::to_string(leftLeaves.Get(i)->GetId()) +
                       "/$ns3::TcpL4Protocol/RttEstimatorType",
                       TypeIdValue(RttMeanDeviation::GetTypeId()));
       }


      Ptr<Socket> sock = Socket::CreateSocket(leftLeaves.Get(i), TcpSocketFactory::GetTypeId());
      Ipv4Address destIp = rightLeaves.Get(i)->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal();
  
      Ptr<TutorialApp> app = CreateObject<TutorialApp>();
    
      bool isBulk = (i < nLeaf / 2);
      if (isBulk) {
          app->Setup(sock, InetSocketAddress(destIp, port), 1040, 200, DataRate("1Mbps"));
       //    Config::Set("/NodeList/" + std::to_string(leftLeaves.Get(i)->GetId()) + "/$ns3::TcpL4Protocol/RttEstimatorType",
       //         TypeIdValue(RttMeanDeviation::GetTypeId()));
      } else {
          app->Setup(sock, InetSocketAddress(destIp, port), 1040, 40, DataRate("1Mbps"));
       //    Config::Set("/NodeList/" + std::to_string(leftLeaves.Get(i)->GetId()) + "/$ns3::TcpL4Protocol/RttEstimatorType",
       //         TypeIdValue(RttPeakHopper::GetTypeId()));
      }
    
      leftLeaves.Get(i)->AddApplication(app);




      double start_time = uv->GetValue(1.0, 100.0);
      app->SetStartTime(Seconds(start_time));




      if (i == 0) {
          Simulator::Schedule(Seconds(start_time + 0.1), &Config::ConnectWithoutContext,
                              "/NodeList/" + std::to_string(leftLeaves.Get(0)->GetId()) + "/$ns3::TcpL4Protocol/SocketList/0/RTT",
                              MakeCallback(&RttTracer));
      }
  }




  Simulator::Stop(Seconds(simTime));
  Simulator::Run();
  rttFile.close();
  Simulator::Destroy();




  return 0;
}




// set title "RTT vs Simulation time"
// set xlabel "Time (seconds)"
// set ylabel "RTT Value (seconds)"
// set grid
// set terminal png size 800,600








// set output "scratch/rtt_scenarioA.png"
// plot "scratch/scenario_a_mixed.dat" using 1:2 with linespoints ls 1 title "Standard TCP RTT"
