// Included inside Ui::Impl. The landmarks are surveyed; enemy payload state is not public intel.
void orbitalControls(const Game& g,const View& v) {
 const float y=m+portOffset;
 button({m,y,124,30},Glyph::Orbit,"Spaceport   L",UiCmd::Spaceport,0,v.orbitalDesk?"Close the spaceport desk  /  L":"Open orbital operations and center both facilities",v.orbitalDesk);
 for(int sign:{-1,1}){
  const Box r{m+(sign<0?128:portKeys-40),y,40,30};key(r);
  const float x=r.x+(sign<0?9:31);
  line(x,y+15,x-5*sign,y+10,teal,1.5f);line(x,y+15,x-5*sign,y+20,teal,1.5f);
  text({r.x+(sign<0?18.f:4.f),y,18,30},sign<0?"Q":"E",Code,paper,1);
  area(r,UiCmd::RotateCamera,sign,sign<0?"Rotate camera left  /  hold Q for continuous rotation":"Rotate camera right  /  hold E for continuous rotation");
 }
 if(!v.orbitalDesk||g.players.empty())return;
 const auto& o=g.orbit;int team=g.players[0].team;
 auto at=std::find_if(g.sectors.begin(),g.sectors.end(),[&](const Sector& s){return len(s.pos-g.map.launchPad)<.25f;});
 bool seePad=g.visibleTo(0,g.map.launchPad),access=spaceportTeam(g)==team;
 bool ally=o.owner>=0&&g.players[o.owner].team==team;
 bool seen=freight::visible(g,0,freight::sample(g,g.presentationTime()));
 bool contested=seePad && at!=g.sectors.end()&&at->present==-2;
 const Color state=access?teal:amber;
 Box b{W-m-portWidth,y,portWidth,portHeight};panel(b,state);
 const float x=b.x+13,w=b.w-26;
 glyph(Glyph::Orbit,x,y+10,18,state);
 text({x+26,y+9,w-62,19},"ORBITAL OPERATIONS",Code,state);
 const Box close{b.x+b.w-39,y+7,27,24};key(close);glyph(Glyph::Exit,close.x+6,close.y+5,14,paper);
 area(close,UiCmd::Spaceport,0,"Close the spaceport desk  /  L");
 text({x,y+31,w,27},access?"Launch authority secured":contested?"Launch sector contested":"Capture the launch sector",Lead,access?paper:amber);
 bool operating=seen&&o.phase!=LaunchPhase::Idle;
 bool idle=o.phase==LaunchPhase::Idle;
 auto purchase=[&](SatKind kind,OrbitOrder order,Glyph icon,float dx){
  const bool owned=kind==SatKind::Recon?o.recon[team]:o.comms[team];
  const float price=satelliteCost(kind);
  auto reason=owned?"Already deployed by your team":!access?"Hold the launch pad with a ground unit, bunker or trench":!idle?"Another payload is on the line":g.players[0].credits<price?"Hold sectors to earn the remaining credits":kind==SatKind::Recon?"Fabricate a payload for whole-map team vision":"Fabricate a payload for whole-map team radio coverage";
  const bool enabled=access&&idle&&!owned&&g.players[0].credits>=price;
  const Box cell{x+dx,y+108,(w-6)*.5f,41};
  key(cell,false,enabled);
  glyph(icon,cell.x+8,cell.y+11,19,enabled?teal:edge);
  text({cell.x+34,cell.y+2,cell.w-38,19},kind==SatKind::Recon?"Recon":"Relay",Small,enabled?paper:secondary);
  text({cell.x+34,cell.y+19,cell.w-38,18},print("%d cr / %d s",int(price),int(fabricationSeconds(kind))),Code,enabled?amber:secondary);
  area(cell,enabled?UiCmd::OrbitOrder:UiCmd::Consume,int(order),reason);
 };
 if(operating){
  text({x,y+60,w,17},print("%s   /   %s",o.payload==SatKind::Recon?"RECON":"COMMS",phaseName(o.phase)),Code,amber);
  float progress=o.duration>0?sat(o.elapsed/o.duration):1.f;
  meter({x,y+85,w-87,8},progress,access||o.phase==LaunchPhase::Ascent?teal:amber);
  text({x+w-87,y+79,87,20},o.laneBlocked?std::string("BLOCKED"):o.phase==LaunchPhase::AwaitingTransfer?std::string("READY"):!access&&ally&&o.phase!=LaunchPhase::Ascent?std::string("ON HOLD"):print("%.0f s",std::ceil(std::max(0.f,o.duration-o.elapsed))),Code,o.laneBlocked?danger:secondary,2);
 }else{
  text({x,y+59,w,19},access?"Payload works ready for an order.":"Hold the pad with a ground unit or fieldwork.",Small,secondary);
  text({x,y+81,w,17},"1  FABRICATE    2  ESCORT    3  LAUNCH",Code,amber);
 }
 purchase(SatKind::Recon,OrbitOrder::BuildRecon,Glyph::Eye,0);purchase(SatKind::Comms,OrbitOrder::BuildComms,Glyph::Radio,(w+6)*.5f);
 bool waiting=ally && o.phase==LaunchPhase::AwaitingTransfer;
 if(ally&&o.laneBlocked){
  float cost=roadRepairCost();
  orderCell({x,y+155,w,32},Glyph::Trench,print("Repair freight lane  /  %dcr",int(cost)),UiCmd::OrbitOrder,int(OrbitOrder::RepairLane),
      "Restore cratered pavement near the carrier; buildings and barriers must be cleared separately",access&&g.players[0].credits>=cost);
 }else orderCell({x,y+155,w,32},Glyph::Next,waiting?"Dispatch completed payload":"Dispatch to launch pad",UiCmd::OrbitOrder,int(OrbitOrder::Dispatch),"Release the carrier from the works; protect it until launch",access&&waiting);
 if(ally&&cargoExposed(o))text({x,y+191,w,18},print("Freight integrity  %d%%   /   %s",int(o.health+.5f),o.laneBlocked?"clear the lane":"interceptable"),Micro,o.health<40?danger:secondary);
 else text({x,y+191,w,18},"Works and launch pad are linked on your chart.",Micro,secondary);
 line(x,y+215,x+w,y+215,rule);
 glyph(Glyph::Eye,x,y+225,16,o.recon[team]?teal:secondary);text({x+24,y+221,w*.48f-23,23},o.recon[team]?"Vision online":"Vision offline",Small,o.recon[team]?teal:secondary);
 glyph(Glyph::Radio,x+w*.52f,y+225,16,o.comms[team]?teal:secondary);text({x+w*.52f+24,y+221,w*.48f-23,23},o.comms[team]?"Relay online":"Relay offline",Small,o.comms[team]?teal:secondary);
}
