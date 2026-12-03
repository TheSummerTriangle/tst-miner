// SPDX-License-Identifier: GPL-3.0-or-later
#include "tst/stratum.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <limits>

using namespace tst::stratum;
namespace {
unsigned assertions = 0;
void check(bool ok, const char* why) { ++assertions; if (!ok) throw std::runtime_error(why); }
template<class E = ProtocolError, class F> void rejects(F f) {
    bool threw = false; try { f(); } catch (const E&) { threw = true; }
    check(threw,"expected bounded protocol failure");
}
std::string request_id(const std::string& frame) {
    const auto start = frame.find("\"id\":\"")+6;
    return frame.substr(start,frame.find('"',start)-start);
}
std::string response(std::string id, std::string result, std::string method = "", std::string error = "null") {
    return "{\"jsonrpc\":\"2.0\",\"id\":\""+id+"\",\"method\":\""+method+"\",\"result\":"+result+",\"error\":"+error+"}";
}
std::string job(std::string id = "\"mock-A\"", bool reduced = true) {
    return "{\"algo\":\"cuckaroo\",\"edgebits\":"+std::string(reduced?"10":"29")+
        ",\"proofsize\":32,\"noncebytes\":4,\"job_id\":"+id+
        ",\"height\":9007199254740993,\"difficulty\":340282366920938463463374607431768211455,\"pre_pow\":\""+
        tst::c29s::hex(tst::solver::synthetic_job(0,18).pre_pow)+"\""+
        (reduced?",\"tst_synthetic\":true,\"tst_seed\":0,\"tst_nonce\":18":"")+"}";
}
std::string auth(Protocol& protocol) {
    protocol.connected(0);
    auto out = protocol.outgoing(); check(out.size()==1 && out[0].find("\"method\":\"login\"")!=out[0].npos,"login missing");
    protocol.receive(response(request_id(out[0]),"\"ok\"","login"),1);
    out = protocol.outgoing(); check(out.size()==1,"job request missing");
    return request_id(out[0]);
}
void basics() {
    Statistics stats; Protocol p({},stats);
    const auto id = auth(p);
    p.receive(response(id,job("18446744073709551615",false),"getjobtemplate"),2);
    check(p.authenticated() && stats.authentications==1 && stats.jobs==1,"authentication/job lifecycle");
    check(p.current()->height==9007199254740993ULL,"height lost integer precision");
    check(p.current()->wire_id.numeric && p.current()->wire_id.text=="18446744073709551615","job id lost type/precision");
    check(p.current()->difficulty.words==std::array<std::uint32_t,4>{0xffffffff,0xffffffff,0xffffffff,0xffffffff},"difficulty lost precision");
    check(p.current()->work.graph.edge_bits==29 && !p.current()->work.synthetic,"mainnet metadata relabeled");
    const auto generation = p.current()->work.identity.generation;
    p.receive(response("Stratum",job("18446744073709551615",false),"getjobtemplate"),3);
    check(stats.duplicate_jobs==1 && p.current()->work.identity.generation==generation,"duplicate job restarted");
    p.disconnected(); check(!p.current() && !p.authenticated(),"disconnect retained work/auth");
    Statistics nested; Protocol on_login({},nested);
    on_login.connected(0); auto req = on_login.outgoing();
    on_login.receive(response(request_id(req[0]),job(),"getjobtemplate"),1);
    check(on_login.authenticated() && nested.jobs==1 && on_login.outgoing().empty(),"job-on-login unsupported");
}
void lifecycle() {
    Statistics stats; Protocol p({},stats);
    const auto id = auth(p);
    p.receive(response(id,job(),"getjobtemplate"),2);
    auto work = p.current()->work;
    tst::solver::CpuReferenceSolver solver;
    const auto solved = solver.solve(work);
    check(!solved.candidates.empty(),"deterministic reduced proof missing");
    auto candidate = solved.candidates.front();
    p.receive("{\"method\":\"job\",\"params\":"+job("\"opaque/job-B\"")+"}",3);
    check(stats.replacements==1,"same-height job replacement ignored");
    check(!p.submit(candidate,4) && stats.stale_dropped==1 && p.outgoing().empty(),"stale proof submitted");
    candidate.identity = p.current()->work.identity;
    check(p.submit(candidate,5),"current proof refused");
    auto out = p.outgoing(); auto submit_id = request_id(out[0]);
    check(out[0].find("\"job_id\":\"opaque/job-B\"")!=out[0].npos,"opaque wire job id not preserved");
    check(out[0].find("9007199254740993")!=out[0].npos,"submission height rounded");
    p.receive(response("Stratum",job("\"C\""),"getjobtemplate"),6);
    p.receive(response(submit_id,"\"stale\"","submit"),7);
    check(stats.remote_stale==1 && stats.late_responses==1 && stats.accepted==0,"late old-job reply misattributed");
    candidate.identity = p.current()->work.identity;
    check(p.submit(candidate,8),"current C proof refused"); out = p.outgoing();
    p.receive(response(request_id(out[0]),"null","submit","{\"code\":-32502,\"message\":\"wrong hash\"}"),9);
    check(stats.rejected==1,"rejected submission not counted");
    check(p.submit(candidate,10),"current proof refused"); out = p.outgoing();
    p.receive(response(request_id(out[0]),"\"ok\"","submit"),11);
    check(stats.accepted==1,"accepted submission not counted");
    p.receive(response("unknown","\"ok\"","submit"),12);
    check(stats.ignored_responses==1 && stats.accepted==1,"unmatched response accepted");
    p.submit(candidate,13); out = p.outgoing(); submit_id = request_id(out[0]);
    p.disconnected(); check(stats.lost_submissions==1,"lost in-flight proof not recorded");
    p.connected(14); out = p.outgoing();
    check(out.size()==1 && out[0].find("submit")==out[0].npos && request_id(out[0])!=submit_id,"proof replayed on reconnect");
    p.receive(response(submit_id,"\"ok\"","submit"),15);
    check(stats.accepted==1,"previous-connection response accepted");
}
void malformed() {
    for (const auto& frame : std::vector<std::string>{"{broken}","[]","{\"id\":1,\"id\":2}",std::string(16385,'x'),
          "{\"x\":\"\\uD800\"}","{\"x\":NaN}","{\"a\":[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]}"}) {
        Statistics s; Protocol p({},s); rejects([&] { p.receive(frame,0); });
    }
    for (const auto& [from,to] : std::vector<std::pair<std::string,std::string>>{
          {"\"proofsize\":32","\"proofsize\":42"},{"\"noncebytes\":4","\"noncebytes\":8"},
          {"\"edgebits\":10","\"edgebits\":30"},{"\"cuckaroo\"","\"cuckarood\""},
          {"340282366920938463463374607431768211455","340282366920938463463374607431768211456"},
          {"340282366920938463463374607431768211455","1.5"},{"340282366920938463463374607431768211455","0"},
          {"9007199254740993","18446744073709551616"},{"\"tst_synthetic\":true","\"tst_synthetic\":false"}}) {
        Statistics s; Protocol p({},s); auto id = auth(p);
        auto payload = job(); payload.replace(payload.find(from),from.size(),to);
        rejects([&] { p.receive(response(id,payload,"getjobtemplate"),2); });
    }
    Statistics s; Protocol p({},s); p.connected(0); auto out = p.outgoing();
    rejects([&] { p.receive(response(request_id(out[0]),"\"ok\"","submit"),1); });
    rejects([&] { p.receive(response(request_id(out[0]),"\"ok\"","login","{\"code\":-1}"),1); });
    Statistics rejected; Protocol bad({},rejected); bad.connected(0); out = bad.outgoing();
    rejects<AuthenticationError>([&] { bad.receive(response(request_id(out[0]),"null","login","{\"code\":-1}"),1); });
    check(rejected.authentication_failures==1,"failed auth not counted");
}
void timing() {
    check(backoff_ms(0,25,100)==25 && backoff_ms(1,25,100)==50 && backoff_ms(20,25,100)==100,"backoff not bounded");
    rejects<std::invalid_argument>([] { backoff_ms(0,100,50); });
    Statistics s; ProtocolConfig cfg; cfg.response_timeout_ms=50; cfg.keepalive_ms=50;
    Protocol p(cfg,s); p.connected(0); p.tick(49);
    rejects<DeadlineError>([&] { p.tick(50); });
    Statistics alive; Protocol q(cfg,alive); auto id=auth(q);
    q.receive(response(id,job(),"getjobtemplate"),2); q.tick(53);
    auto out=q.outgoing(); check(out.size()==1 && alive.keepalives==1,"idle keepalive missing");
    q.receive(response(request_id(out[0]),"\"ok\"","keepalive"),54);
    std::stop_source stop; stop.request_stop();
    RunConfig run; run.port=44444; tst::solver::CpuReferenceSolver solver;
    const auto report=run_local(run,solver,stop.get_token());
    check(report.reason=="cancelled" && report.statistics.connections==0,"pre-cancelled session connected");
    run.port=19950; rejects<std::invalid_argument>([&] { run_local(run,solver); });
}
}
int main() {
    try { basics(); lifecycle(); malformed(); timing(); std::cout << "PASS: " << assertions << " protocol assertions; offline/reduced only\n"; return 0; }
    catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}
