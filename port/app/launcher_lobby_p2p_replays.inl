// Replays sent to another player in the peer lobby. Included inside PeerLobby::Impl
// (launcher_lobby_p2p.cpp), so it shares the peers, the encrypted messages and the notices.
//
// The flow, between two launchers that both say "rp": 1 in their hello:
//   1. The sender offers a file: rp_offer {x, name, size, hash, n}, an acknowledged event like a
//      match request. Nothing of the file is sent yet.
//   2. The receiver's player accepts or declines it: rp_answer {x, ok, code}.
//   3. On a yes the sender streams the file in n chunks of replay_chunk bytes ("rc" {x, i, d}, d in
//      base64), at most replay_window chunks unacknowledged at a time. The receiver acknowledges
//      each one ("ra" {x, i, n}, n = how many chunks it holds from the start) and the sender sends
//      again a chunk that is not acknowledged after replay_resend_ms.
//   4. With every chunk in, the receiver checks the size and the BLAKE2b hash from the offer and
//      writes the file into the folder its player's launcher named. Either side can stop it
//      (rp_cancel {x, code}), and a transfer that moves no chunk for replay_stall_ms fails.
// Chunks are sized so a chunk message stays under send_data's 500 bytes, like every other message.
// SPDX-License-Identifier: GPL-2.0-or-later

  static constexpr size_t replay_chunk=320;                 // 428 characters of base64 in a chunk message
  static constexpr uint64_t replay_max_bytes=8ull<<20;      // a .slpz is 8 to 12 times smaller than its .slp
  static constexpr size_t replay_window=32;                 // chunks out and not yet acknowledged
  static constexpr ULONGLONG replay_resend_ms=700;
  static constexpr ULONGLONG replay_offer_ms=60000;         // how long an offer waits for the other player
  static constexpr ULONGLONG replay_stall_ms=20000;         // no chunk moved for this long: the transfer failed
  static constexpr ULONGLONG replay_keep_ms=600000;         // finished transfers stay listed this long
  static constexpr size_t replay_max_outgoing=3,replay_max_incoming=2;

  struct Transfer {
    std::string peer,file;                  // the other player; the replay's file name
    bool outgoing=false;
    // offered (ours, waiting for an answer), incoming (theirs, waiting for ours), sending, receiving,
    // done, declined, cancelled, expired, missed, failed
    std::string state;
    std::string code;                       // why it ended, for the front end (declined, hidden, busy, damaged, ...)
    std::string data;                       // the file: read at the offer, or put together from the chunks
    uint64_t size=0; uint32_t total=0;      // bytes, chunks
    std::string hash;                       // BLAKE2b-256 of the file, 64 hex digits
    std::vector<bool> have;                 // sender: acknowledged; receiver: received
    uint32_t count=0,front=0,next=0;        // chunks in have; the first one not in have; the next new one to send
    std::map<uint32_t,ULONGLONG> flight;    // sender: chunks out, when each was last sent
    std::string folder,saved;               // receiver: where its player wants it, where it went
    ULONGLONG created=0,expires=0,progress=0,ended=0;
  };
  std::map<std::string,Transfer> transfers;   // by transfer id

  static bool replay_file_name(const std::string& name) {
    if(name.empty() || name.size()>96 || name[0]=='.' || name.back()==' ' || name.back()=='.') return false;
    for(unsigned char c:name) if(c<32 || c>=127 || std::strchr("/\\:*?\"<>|",c)) return false;
    auto lower=name; std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    auto ends=[&](const char* tail){ const size_t n=std::strlen(tail); return lower.size()>n && lower.compare(lower.size()-n,n,tail)==0; };
    return ends(".slp") || ends(".slpz");
  }
  static std::string replay_hash(const std::string& data) {
    Bytes32 out{};
    crypto_blake2b(out.data(),out.size(),reinterpret_cast<const uint8_t*>(data.data()),data.size());
    return hex(out.data(),out.size());
  }
  static std::string base64(const char* data,size_t size) {
    static constexpr char table[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; out.reserve((size+2)/3*4);
    for(size_t i=0;i<size;i+=3) {
      const uint32_t v=(static_cast<uint8_t>(data[i])<<16)|(i+1<size?static_cast<uint8_t>(data[i+1])<<8:0)|(i+2<size?static_cast<uint8_t>(data[i+2]):0);
      out+=table[(v>>18)&63]; out+=table[(v>>12)&63];
      out+=i+1<size?table[(v>>6)&63]:'='; out+=i+2<size?table[v&63]:'=';
    }
    return out;
  }
  static bool unbase64(const std::string& text,std::string& out) {
    if(text.size()%4) return false;
    out.clear(); out.reserve(text.size()/4*3);
    auto value=[](char c)->int {
      if(c>='A' && c<='Z') return c-'A';
      if(c>='a' && c<='z') return c-'a'+26;
      if(c>='0' && c<='9') return c-'0'+52;
      return c=='+'?62:c=='/'?63:-1;
    };
    for(size_t i=0;i<text.size();i+=4) {
      const int a=value(text[i]),b=value(text[i+1]);
      const bool last=i+4==text.size();
      const int c=last && text[i+2]=='='?-2:value(text[i+2]),d=last && text[i+3]=='='?-2:value(text[i+3]);
      if(a<0 || b<0 || c==-1 || d==-1 || (c==-2 && d!=-2)) return false;
      out+=static_cast<char>((a<<2)|(b>>4));
      if(c>=0) out+=static_cast<char>(((b&15)<<4)|(c>>2));
      if(d>=0) out+=static_cast<char>(((c&3)<<6)|d);
    }
    return true;
  }
  uint32_t replay_chunk_size(const Transfer& t,uint32_t index) const {
    return index+1<t.total?static_cast<uint32_t>(replay_chunk):static_cast<uint32_t>(t.size-static_cast<uint64_t>(t.total-1)*replay_chunk);
  }
  static std::string size_text(uint64_t bytes) {
    char text[32];
    if(bytes>=1024*1024) std::snprintf(text,sizeof text,"%.1f MB",bytes/(1024.0*1024.0));
    else std::snprintf(text,sizeof text,"%u KB",static_cast<unsigned>((bytes+1023)/1024));
    return text;
  }
  bool replay_live(const Transfer& t) const {
    return t.state=="offered" || t.state=="incoming" || t.state=="sending" || t.state=="receiving";
  }
  bool replay_busy() const {
    for(const auto& item:transfers) if(item.second.state=="sending" || item.second.state=="receiving") return true;
    return false;
  }
  // A transfer that will not move again: its buffers go, the entry stays listed for a while.
  void replay_end(Transfer& t,const std::string& state,const std::string& code=std::string()) {
    t.state=state; t.code=code; t.ended=GetTickCount64();
    t.flight.clear(); std::string().swap(t.data); std::vector<bool>().swap(t.have);
  }
  bool replay_peer_online(const std::string& other,const Peer& peer) const {
    return peer.seen && GetTickCount64()-peer.seen<20000 && private_reach(other,peer);
  }

  // ---- commands ----
  // replay_send: target, path (UTF-8), optional name (the file name the other player sees).
  void replay_send(const Json& data) {
    const auto target=data.value("target",std::string());
    auto peer=peers.find(target);
    if(peer==peers.end() || !replay_peer_online(target,peer->second)) throw std::runtime_error(lang::tr("lobby.replay.unreachable"));
    const auto name=peer_name(target);
    if(!peer->second.replays) throw std::runtime_error(lang::tr("lobby.replay.unsupported",{{"name",name}}));
    size_t outgoing=0;
    for(const auto& item:transfers) if(item.second.outgoing && replay_live(item.second)) ++outgoing;
    if(outgoing>=replay_max_outgoing) throw std::runtime_error(lang::tr("lobby.replay.busy"));
    const auto path=data.value("path",std::string());
    std::error_code ec;
    const auto fs_path=std::filesystem::u8path(path);
    const auto size=std::filesystem::file_size(fs_path,ec);
    auto file=data.value("name",std::string());
    if(file.empty()) file=fs_path.filename().u8string();
    if(ec || path.empty() || !replay_file_name(file)) throw std::runtime_error(lang::tr("lobby.replay.not_replay"));
    if(size==0 || size>replay_max_bytes) throw std::runtime_error(lang::tr("lobby.replay.too_big",{{"size",size_text(replay_max_bytes)}}));
    std::ifstream in(fs_path,std::ios::binary);
    std::string bytes(static_cast<size_t>(size),'\0');
    if(!in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()))) throw std::runtime_error(lang::tr("lobby.replay.not_replay"));
    const auto xid=nonce_id();
    auto& t=transfers[xid];
    t.peer=target; t.file=file; t.outgoing=true; t.state="offered";
    t.size=bytes.size(); t.total=static_cast<uint32_t>((t.size+replay_chunk-1)/replay_chunk);
    t.hash=replay_hash(bytes); t.data=std::move(bytes);
    const auto now=GetTickCount64(); t.created=now; t.expires=now+replay_offer_ms;
    queue_event(target,"rp_offer",{{"x",xid},{"name",file},{"size",t.size},{"hash",t.hash},{"n",t.total}});
    say("lobby.replay.offered",{{"name",name},{"file",file}},"replay_offered");
    log("replay "+short_id(xid)+" offered to "+short_id(target)+", "+std::to_string(t.size)+" bytes");
    replay_trim();
  }
  // replay_accept: id, folder (UTF-8, where the file goes). replay_decline: id.
  void replay_answer(const Json& data,bool ok) {
    const auto xid=data.value("id",std::string());
    auto it=transfers.find(xid);
    if(it==transfers.end() || it->second.state!="incoming") throw std::runtime_error(lang::tr("lobby.replay.gone"));
    auto& t=it->second;
    if(!ok) {
      queue_event(t.peer,"rp_answer",{{"x",xid},{"ok",false},{"code","declined"}});
      replay_end(t,"declined","user");
      return;
    }
    const auto folder=data.value("folder",std::string());
    if(folder.empty()) throw std::runtime_error(lang::tr("lobby.replay.no_folder"));
    t.folder=folder; t.state="receiving";
    t.data.assign(static_cast<size_t>(t.size),'\0'); t.have.assign(t.total,false);
    t.progress=GetTickCount64();
    queue_event(t.peer,"rp_answer",{{"x",xid},{"ok",true}});
    log("replay "+short_id(xid)+" accepted from "+short_id(t.peer));
  }
  // replay_cancel: id. Stops a transfer either side started, at any point before it is done.
  void replay_cancel(const Json& data) {
    const auto xid=data.value("id",std::string());
    auto it=transfers.find(xid);
    if(it==transfers.end() || !replay_live(it->second)) return;
    auto& t=it->second;
    queue_event(t.peer,"rp_cancel",{{"x",xid},{"code",t.state=="incoming"?"declined":"user"}});
    replay_end(t,t.state=="incoming"?"declined":"cancelled","user");
  }

  // ---- events from the other launcher (acknowledged; false = not understood) ----
  bool replay_event(const std::string& sender,Peer& peer,const std::string& action,const Json& data) {
    if(test.no_replays) return false;
    const auto xid=data.value("x",std::string());
    if(!hex_text(xid,32)) return true;   // understood, and ignored
    const auto name=peer_name(sender);
    const auto now=GetTickCount64();
    if(action=="rp_offer") {
      if(transfers.count(xid)) return true;   // a resend
      const auto file=data.value("name",std::string()),hash=data.value("hash",std::string());
      const bool sized=data.count("size") && data["size"].is_number_unsigned() && data.count("n") && data["n"].is_number_unsigned();
      const uint64_t size=sized?data["size"].get<uint64_t>():0;
      const uint64_t total=sized?data["n"].get<uint64_t>():0;
      if(!replay_file_name(file) || !hex_text(hash,64) || size==0 || size>replay_max_bytes || total!=(size+replay_chunk-1)/replay_chunk) {
        queue_event(sender,"rp_answer",{{"x",xid},{"ok",false},{"code","invalid"}});
        return true;
      }
      if(private_blocked.count(sender) || blocked.count(sender) || !private_reach(sender,peer)) {
        queue_event(sender,"rp_answer",{{"x",xid},{"ok",false},{"code","hidden"}});
        return true;
      }
      size_t incoming=0; bool theirs=false;
      for(const auto& item:transfers) if(!item.second.outgoing && replay_live(item.second)) {
        ++incoming; if(item.second.peer==sender) theirs=true;
      }
      if(theirs || incoming>=replay_max_incoming) {
        queue_event(sender,"rp_answer",{{"x",xid},{"ok",false},{"code","busy"}});
        return true;
      }
      auto& t=transfers[xid];
      t.peer=sender; t.file=file; t.state="incoming"; t.size=size; t.total=static_cast<uint32_t>(total); t.hash=hash;
      t.created=now; t.expires=now+replay_offer_ms;
      say("lobby.replay.incoming",{{"name",name},{"file",file},{"size",size_text(size)},{"id",xid}},"replay_offer");
      log("replay "+short_id(xid)+" offered by "+short_id(sender)+", "+std::to_string(size)+" bytes");
      replay_trim();
      return true;
    }
    auto it=transfers.find(xid);
    if(it==transfers.end() || it->second.peer!=sender) return true;
    auto& t=it->second;
    if(action=="rp_answer") {
      if(!t.outgoing || t.state!="offered") return true;
      if(data.value("ok",false)) {
        t.state="sending"; t.have.assign(t.total,false); t.progress=now;
        log("replay "+short_id(xid)+" accepted by "+short_id(sender));
      } else {
        const auto code=data.value("code",std::string("declined"));
        say(code=="busy"?"lobby.replay.declined.busy":code=="hidden"?"lobby.replay.declined.hidden":"lobby.replay.declined",
            {{"name",name},{"file",t.file}},"replay_declined");
        replay_end(t,"declined",code=="busy"||code=="hidden"||code=="invalid"?code:"declined");
      }
      return true;
    }
    if(action=="rp_cancel") {
      if(!replay_live(t)) return true;
      if(t.state=="incoming") replay_end(t,"missed","cancelled");
      else {
        const auto code=data.value("code",std::string());
        if(t.outgoing && t.state=="offered" && code=="declined") {
          say("lobby.replay.declined",{{"name",name},{"file",t.file}},"replay_declined");
          replay_end(t,"declined","declined");
        } else {
          say(code=="damaged"?"lobby.replay.failed":"lobby.replay.cancelled_by",{{"name",name},{"file",t.file}},"replay_failed");
          replay_end(t,code=="damaged"?"failed":"cancelled",code=="damaged"?"damaged":"other");
        }
      }
      return true;
    }
    return false;
  }

  // ---- chunks and their acknowledgments (not events: the transfer resends by itself) ----
  void replay_data(const std::string& sender,const std::string& kind,const Json& content) {
    if(test.no_replays) return;
    const auto xid=content.value("x",std::string());
    auto it=transfers.find(xid);
    if(it==transfers.end() || it->second.peer!=sender) return;
    auto& t=it->second;
    if(!content.count("i") || !content["i"].is_number_unsigned()) return;
    const auto index=content["i"].get<uint64_t>();
    const auto now=GetTickCount64();
    if(kind=="rc") {
      if(t.outgoing) return;
      // A late copy after the end: say again that everything is here, so the sender finishes too.
      if(t.state=="done") { send_data(sender,{{"k","ra"},{"x",xid},{"i",index},{"n",t.total}}); return; }
      if(t.state!="receiving" || index>=t.total) return;
      std::string bytes;
      if(!unbase64(content.value("d",std::string()),bytes) || bytes.size()!=replay_chunk_size(t,static_cast<uint32_t>(index))) return;
      if(!t.have[index]) {
        std::memcpy(&t.data[static_cast<size_t>(index*replay_chunk)],bytes.data(),bytes.size());
        t.have[index]=true; ++t.count; t.progress=now;
        while(t.front<t.total && t.have[t.front]) ++t.front;
      }
      send_data(sender,{{"k","ra"},{"x",xid},{"i",index},{"n",t.front}});
      if(t.count==t.total) replay_finish(xid,t);
    } else if(kind=="ra") {
      if(!t.outgoing || t.state!="sending") return;
      const uint64_t front=content.count("n") && content["n"].is_number_unsigned()?std::min<uint64_t>(content["n"].get<uint64_t>(),t.total):0;
      auto mark=[&](uint64_t i) {
        if(i>=t.total || t.have[i]) return;
        t.have[i]=true; ++t.count; t.flight.erase(static_cast<uint32_t>(i)); t.progress=now;
      };
      mark(index);
      for(uint64_t i=t.front;i<front;++i) mark(i);
      while(t.front<t.total && t.have[t.front]) ++t.front;
      if(t.count==t.total) {
        say("lobby.replay.sent",{{"name",peer_name(sender)},{"file",t.file}},"replay_sent");
        log("replay "+short_id(xid)+" delivered to "+short_id(sender));
        replay_end(t,"done");
      }
    }
  }
  // Every chunk is in: check it against the offer and write it beside the player's other replays.
  void replay_finish(const std::string& xid,Transfer& t) {
    const auto name=peer_name(t.peer);
    if(t.data.size()!=t.size || replay_hash(t.data)!=t.hash) {
      queue_event(t.peer,"rp_cancel",{{"x",xid},{"code","damaged"}});
      say("lobby.replay.failed",{{"name",name},{"file",t.file}},"replay_failed");
      log("replay "+short_id(xid)+" from "+short_id(t.peer)+" did not match its hash");
      replay_end(t,"failed","damaged");
      return;
    }
    std::error_code ec;
    const auto folder=std::filesystem::u8path(t.folder);
    std::filesystem::create_directories(folder,ec);
    // Never over a file that is there: "name (2).slpz", "name (3).slpz", ...
    const auto dot=t.file.rfind('.');
    const auto stem=t.file.substr(0,dot),ext=t.file.substr(dot);
    std::filesystem::path target=folder/std::filesystem::u8path(t.file);
    for(int n=2;std::filesystem::exists(target,ec) && n<1000;++n)
      target=folder/std::filesystem::u8path(stem+" ("+std::to_string(n)+")"+ext);
    const auto partial=target.u8string()+".part";
    bool written=false;
    {
      std::ofstream out(std::filesystem::u8path(partial),std::ios::binary|std::ios::trunc);
      written=out && out.write(t.data.data(),static_cast<std::streamsize>(t.data.size())) && out.flush();
    }
    if(written) { std::filesystem::rename(std::filesystem::u8path(partial),target,ec); written=!ec; }
    if(!written) {
      std::filesystem::remove(std::filesystem::u8path(partial),ec);
      queue_event(t.peer,"rp_cancel",{{"x",xid},{"code","write"}});
      say("lobby.replay.write_failed",{{"name",name},{"file",t.file}},"replay_failed");
      log("replay "+short_id(xid)+" could not be written");
      replay_end(t,"failed","write");
      return;
    }
    t.saved=target.u8string();
    say("lobby.replay.saved",{{"name",name},{"file",target.filename().u8string()}},"replay_saved");
    log("replay "+short_id(xid)+" received from "+short_id(t.peer)+", "+std::to_string(t.size)+" bytes");
    replay_end(t,"done");
  }

  void replay_send_chunk(const std::string& xid,Transfer& t,uint32_t index,ULONGLONG now) {
    send_data(t.peer,{{"k","rc"},{"x",xid},{"i",index},
                      {"d",base64(t.data.data()+static_cast<size_t>(index)*replay_chunk,replay_chunk_size(t,index))}});
    t.flight[index]=now;
  }
  void replay_tick(ULONGLONG now) {
    for(auto& item:transfers) {
      const auto& xid=item.first; auto& t=item.second;
      const auto name=peer_name(t.peer);
      if(t.state=="offered" && now>=t.expires) {
        queue_event(t.peer,"rp_cancel",{{"x",xid},{"code","expired"}});
        say("lobby.replay.no_answer",{{"name",name},{"file",t.file}},"replay_expired");
        replay_end(t,"expired");
      } else if(t.state=="incoming" && now>=t.expires) {
        replay_end(t,"missed","expired");
      } else if((t.state=="sending" || t.state=="receiving") && now>t.progress && now-t.progress>=replay_stall_ms) {
        queue_event(t.peer,"rp_cancel",{{"x",xid},{"code","stalled"}});
        say("lobby.replay.stalled",{{"name",name},{"file",t.file}},"replay_failed");
        log("replay "+short_id(xid)+" stalled at "+std::to_string(t.count)+" of "+std::to_string(t.total)+" chunks");
        replay_end(t,"failed","stalled");
      } else if(t.state=="sending") {
        for(auto& f:t.flight) if(now>f.second && now-f.second>=replay_resend_ms) replay_send_chunk(xid,t,f.first,now);
        while(t.flight.size()<replay_window && t.next<t.total) {
          const auto index=t.next++;
          if(!t.have[index]) replay_send_chunk(xid,t,index,now);
        }
      }
    }
    for(auto it=transfers.begin();it!=transfers.end();)
      if(!replay_live(it->second) && it->second.ended && now>it->second.ended && now-it->second.ended>=replay_keep_ms) it=transfers.erase(it); else ++it;
  }
  // Finished transfers the player left lying around must not grow without end.
  void replay_trim() {
    while(transfers.size()>24) {
      auto oldest=transfers.end();
      for(auto it=transfers.begin();it!=transfers.end();++it)
        if(!replay_live(it->second) && (oldest==transfers.end() || it->second.created<oldest->second.created)) oldest=it;
      if(oldest==transfers.end()) break;
      transfers.erase(oldest);
    }
  }
  Json replay_state() const {
    Json list=Json::array();
    const auto now=GetTickCount64();
    for(const auto& item:transfers) {
      const auto& t=item.second;
      Json entry={{"id",item.first},{"peer",t.peer},{"name",peer_name(t.peer)},{"file",t.file},{"size",t.size},
                  {"outgoing",t.outgoing},{"created",t.created},{"state",t.state},{"code",t.code},{"done",t.state=="done"?t.total:t.count},{"total",t.total},
                  {"remaining",replay_live(t) && (t.state=="offered" || t.state=="incoming") && t.expires>now?static_cast<int>((t.expires-now)/1000):0}};
      if(!t.saved.empty()) entry["path"]=t.saved;
      list.push_back(entry);
    }
    return list;
  }
