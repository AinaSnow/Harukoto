#include "../../Core/MeowpuutCore.h"
#include <cassert>
#include <limits>
#include <string>

// The sorted builder is an optimization, not a new contract. Compare the
// observable native lists (including expansions) after each batch of writes.
static std::string compare(MPNSession *a, MPNSession *b, int script, const char *reading) {
    for(auto *session:{a,b}) {
        mpn_clear(session);
        mpn_set_simplified(session,script);
        assert(mpn_set_input(session,reading));
    }
    assert(mpn_candidate_count(a));
    const std::string first=mpn_candidate(a,0);
    for(int round=0;;++round) {
        assert(mpn_candidate_count(a)==mpn_candidate_count(b));
        for(size_t i=0;i<mpn_candidate_count(a);++i) {
            assert(std::string(mpn_candidate(a,i))==mpn_candidate(b,i));
            assert(mpn_candidate_consumed(a,i)==mpn_candidate_consumed(b,i));
            assert(mpn_candidate_literal_tail(a,i)==mpn_candidate_literal_tail(b,i));
            assert(mpn_candidate_personal(a,i)==mpn_candidate_personal(b,i));
            MPNCandidateInfo x{},y{};
            assert(mpn_candidate_info(a,i,&x,sizeof(x)) && mpn_candidate_info(b,i,&y,sizeof(y)));
            assert(x.kind==y.kind && x.score_kind==y.score_kind && x.score==y.score);
            assert(x.consumed_bytes==y.consumed_bytes && x.remaining_offset_bytes==y.remaining_offset_bytes);
            const std::string words=mpn_candidate_words(a,i);
            assert(words==mpn_candidate_words(b,i));
        }
        assert(mpn_candidates_can_expand(a)==mpn_candidates_can_expand(b));
        if(!mpn_candidates_can_expand(a)) break;
        assert(round<3 && mpn_expand_candidates(a)==mpn_expand_candidates(b));
    }
    return first;
}

int main() {
    const std::string data="MEOWPUUT-PINYIN-1\n"
        "gongsi\tgong1si1\t攻絲\t攻丝\t6000\n"
        "gongsi\tgong1si1\t公司\t公司\t5800\n"
        "gongsi\tgong1si1\t公私\t公私\t1000\n"
        "jian\tjian4\t見\t见\t8000\n"
        "jian\tjian1\t間\t间\t7000\n"
        "shi\tshi4\t是\t是\t9000\n"
        "shi\tshi2\t時\t时\t8000\n"
        "shijian\tshi2jian1\t時間\t时间\t7000\n";
    auto *lex=mpn_lexicon_create(data.data(),data.size());
    assert(lex);
    auto *a=mpn_session_create(lex), *b=mpn_session_create(lex);
    auto *regular=mpn_personal_create(), *sorted=mpn_personal_create();
    assert(a && b && regular && sorted);
    mpn_set_personal(a,regular);
    mpn_set_personal(b,sorted);
    const auto put=[&](int script,const char *reading,const char *text,double bonus,int expected=1) {
        assert(mpn_personal_set(regular,script,reading,text,bonus)==expected);
        assert(mpn_personal_set_sorted(sorted,script,reading,text,bonus)==expected);
    };
    const auto check=[&] {
        for(int script:{0,1}) for(const auto *q:{"gongsi","jian","shi","shijian","gongsishi","shi'jian"})
            compare(a,b,script,q);
    };
    assert(compare(a,b,1,"gongsi")=="攻丝");
    put(1,"gongsi","公司",1);
    put(1,"gongsi","公私",0.3);
    put(1,"jian","间",1);
    put(1,"shi","时",1.5);
    put(0,"gongsi","公司",1);
    put(0,"shi","時",1.5);
    check();
    assert(compare(a,b,1,"gongsi")=="公司");
    // Existing group before the last, duplicate key, then ordinary mutation.
    put(1,"gongsi","公私",100);
    put(1,"gongsi","公司",0.01);
    put(1,"gongsi","攻丝",0.2);
    put(0,"jian","間",2);
    for(auto *table:{regular,sorted}) assert(mpn_personal_set(table,1,"shi","是",3));
    put(-1,"shi","时",std::numeric_limits<double>::infinity());
    check();
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    assert(!mpn_personal_set_sorted(nullptr,1,"shi","时",1));
    put(1,nullptr,"时",1,0);
    put(1,"","时",1,0);
    put(1,"SHI","时",1,0);
    put(1,"shi4","时",1,0);
    put(1,"shi","",1,0);
    put(1,"shi","时",nan,0);
    const std::string limit(mpn_max_input_bytes(),'z');
    put(1,limit.c_str(),"字",1);
    put(1,(limit+"z").c_str(),"字",1,0);
    check();
    put(1,"jian","间",0);
    put(1,"gongsi","公私",-1);
    put(1,"gongsi",nullptr,nan);
    put(1,"gongsi",nullptr,0);
    put(0,"shi",nullptr,0);
    check();
    assert(compare(a,b,1,"gongsi")=="攻丝" && compare(a,b,0,"gongsi")=="公司");
    for(auto *table:{regular,sorted}) mpn_personal_clear(table);
    put(1,"shi","时",1.5);
    check();
    mpn_personal_destroy(regular);
    mpn_personal_destroy(sorted);
    mpn_session_destroy(a);
    mpn_session_destroy(b);
    mpn_lexicon_destroy(lex);
}
