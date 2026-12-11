// Included inside Ui::Impl. The landmarks are surveyed; enemy payload state is not public intel.
void orbitalControls(const Game& g,const View& v) {
 const float y=m+59;
 button({m,y,132,28},Glyph::Atlas,"Spaceport   L",UiCmd::Spaceport,0,"Open orbital operations and center both facilities",v.orbitalDesk);
 chip({m+136,y,30,28},"<",UiCmd::RotateCamera,-1,false,"Rotate camera left  /  hold Q for continuous rotation");
 chip({m+168,y,30,28},">",UiCmd::RotateCamera,1,false,"Rotate camera right  /  hold E for continuous rotation");
 if(!v.orbitalDesk||g.players.empty())return;
 const auto& o=g.orbit;int team=g.players[0].team;
 auto at=std::find_if(g.sectors.begin(),g.sectors.end(),[&](const Sector& s){return len(s.pos-g.map.launchPad)<.25f;});
 bool seePad=g.visibleTo(0,g.map.launchPad),access=spaceportTeam(g)==team;
 bool ally=o.owner>=0&&g.players[o.owner].team==team;
 bool seen=freight::visible(g,0,freight::sample(g,g.presentationTime()));
 bool contested=seePad && at!=g.sectors.end()&&at->present==-2;
 Box b{W-m-314.f,y,314,228};panel(b,access?teal:amber);float x=b.x+13,w=b.w-26;
 text({x,y+6,w-40,17},"04   /   ORBITAL OPERATIONS",Code,teal);chip({b.x+b.w-32,y+5,25,19},"X",UiCmd::Spaceport,0,false,"Close the spaceport desk  /  L");
 text({x,y+27,w,27},access?"Launch authority secured":contested?"Launch sector contested":"Capture the launch sector",Lead,access?paper:amber);
 bool operating=seen&&o.phase!=LaunchPhase::Idle;
 bool idle=o.phase==LaunchPhase::Idle;
 auto purchase=[&](SatKind kind,OrbitOrder order,Glyph icon,float dx){bool owned=kind==SatKind::Recon?o.recon[team]:o.comms[team];float price=satelliteCost(kind);std::string title=print("%s %dcr / %ds",kind==SatKind::Recon?"Recon":"Relay",int(price),int(fabricationSeconds(kind)));
  auto reason=owned?"Already deployed by your team":!access?"Hold the launch pad with a ground unit, bunker or trench":!idle?"Another payload is on the line":g.players[0].credits<price?"Hold sectors to earn the remaining credits":kind==SatKind::Recon?"Fabricate a payload for whole-map team vision":"Fabricate a payload for whole-map team radio coverage";
  orderCell({x+dx,y+100,(w-5)*.5f,30},icon,title,UiCmd::OrbitOrder,int(order),reason,access&&idle&&!owned&&g.players[0].credits>=price);
 };
 if(operating){
  text({x,y+56,w,17},print("%s   /   %s",o.payload==SatKind::Recon?"RECON":"COMMS",phaseName(o.phase)),Code,amber);
  float progress=o.duration>0?sat(o.elapsed/o.duration):1.f;
  meter({x,y+83,w-87,5},progress,access||o.phase==LaunchPhase::Ascent?teal:amber);
  text({x+w-87,y+73,87,20},o.laneBlocked?std::string("BLOCKED"):o.phase==LaunchPhase::AwaitingTransfer?std::string("READY"):!access&&ally&&o.phase!=LaunchPhase::Ascent?std::string("ON HOLD"):print("%.0f s",std::ceil(std::max(0.f,o.duration-o.elapsed))),Micro,secondary,2);
 }else{
  text({x,y+55,w,18},access?"Payload works ready for an order.":"Hold the pad with a ground unit or fieldwork.",Small,secondary);
  text({x,y+75,w,17},"1   FABRICATE     2   ESCORT     3   LAUNCH",Micro,amber);
 }
 purchase(SatKind::Recon,OrbitOrder::BuildRecon,Glyph::Eye,0);purchase(SatKind::Comms,OrbitOrder::BuildComms,Glyph::Radio,(w+5)*.5f);
 bool waiting=ally && o.phase==LaunchPhase::AwaitingTransfer;
 if(ally&&o.laneBlocked){
  float cost=roadRepairCost();
  orderCell({x,y+136,w,31},Glyph::Trench,print("Repair freight lane  /  %dcr",int(cost)),UiCmd::OrbitOrder,int(OrbitOrder::RepairLane),
      "Restore cratered pavement near the carrier; buildings and barriers must be cleared separately",access&&g.players[0].credits>=cost);
 }else orderCell({x,y+136,w,31},Glyph::Next,waiting?"Dispatch completed payload":"Dispatch to launch pad",UiCmd::OrbitOrder,int(OrbitOrder::Dispatch),"Release the carrier from the works; protect it until launch",access&&waiting);
 if(ally&&cargoExposed(o))text({x,y+170,w,17},print("Freight integrity  %d%%   /   %s",int(o.health+.5f),o.laneBlocked?"clear the lane":"interceptable"),Micro,o.health<40?danger:secondary);
 else text({x,y+170,w,17},"Works and launch pad are linked on your chart.",Micro,secondary);
 line(x,y+192,x+w,y+192,rule);
 glyph(Glyph::Eye,x,y+200,15,o.recon[team]?teal:secondary);text({x+21,y+196,w*.48f-20,23},o.recon[team]?"Vision online":"Vision offline",Small,o.recon[team]?teal:secondary);
 glyph(Glyph::Radio,x+w*.52f,y+200,15,o.comms[team]?teal:secondary);text({x+w*.52f+21,y+196,w*.48f-20,23},o.comms[team]?"Relay online":"Relay offline",Small,o.comms[team]?teal:secondary);
}
