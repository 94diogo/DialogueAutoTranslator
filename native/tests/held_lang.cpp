#include "LanguageGate.h"
#include <cstdio>
#include <cstring>
struct S{const char*l;const char*t;};
int main(){
 const S s[]={
 {"pt","Eu não sei de nada, só estou tentando sobreviver."},{"pt","Você precisa falar com o Jarl, ele pode ajudar."},
 {"pt","Cuidado com os bandidos na estrada, viajante."},{"pt","Isso é tudo o que tenho, pegue e vá embora."},
 {"pt","O que foi? Nunca viu um dragão antes?"},{"pt","Vamos, temos pouco tempo."},{"pt","Sim, senhor. Agora mesmo."},
 {"pt","Obrigado pela ajuda. Aqui está a sua recompensa."},{"pt","Tenho um trabalho para você, se quiser ganhar algumas moedas."},
 {"pt","Que os deuses te protejam, amigo."},{"pt","Não quero problemas aqui."},{"pt","Quem é você e o que faz na minha casa?"},
 {"en","I have a job for you, if you want to earn some coins."},{"en","Watch out for bandits on the road."},{"en","Who goes there? Show yourself!"},
 {"en","That's all I have. Take it and leave."},{"en","Is that so? I never would have guessed."},{"en","Welcome to Riverwood, stranger."},
 {"en","By the Nine, what happened here?"},{"en","Lydia, wait for me outside the gate."},
 {"es","Tengo un trabajo para ti, si quieres ganar unas monedas."},{"es","Cuidado con los bandidos en el camino."},{"es","¿Quién anda ahí? ¡Muéstrate!"},
 {"es","Eso es todo lo que tengo, tómalo y vete."},{"es","Bienvenido a Riverton, forastero."},{"es","¡Por los Nueve, qué ha pasado aquí!"},
 {"it","Ho un lavoro per te, se vuoi guadagnare qualche moneta."},{"it","Attento ai banditi sulla strada."},{"it","Chi va là? Fatti vedere!"},
 {"it","Questo è tutto ciò che ho, prendilo e vattene."},{"it","Benvenuto a Riverwood, straniero."},{"it","Per i Nove, cosa è successo qui?"},
 {"ru","У меня есть для тебя работа, если хочешь заработать пару монет."},{"ru","Берегись бандитов на дороге."},{"ru","Кто там? Покажись!"},
 {"ja","お前に仕事がある。少し稼ぎたいならな。"},{"ja","街道の盗賊に気をつけろ。"},{"ja","誰だ？姿を見せろ！"},{"ja","リバーウッドへようこそ、旅人よ。"},
 {"zh","我有份工作给你，如果你想赚点钱的话。"},{"zh","小心路上的强盗。"},{"zh","谁在那里？出来！"},{"zh","欢迎来到河木镇，陌生人。"},
 {"ko","너에게 일이 하나 있다. 돈을 좀 벌고 싶다면."},{"ko","길가의 산적을 조심해라."},{"ko","거기 누구냐? 모습을 드러내라!"},{"ko","리버우드에 온 것을 환영한다, 낯선 이여."},
 {"de","Ich habe einen Auftrag für dich, wenn du ein paar Münzen verdienen willst."},{"de","Pass auf die Banditen auf der Straße auf."},{"de","Wer da? Zeig dich!"},
 {"de","Das ist alles, was ich habe. Nimm es und verschwinde."},{"de","Willkommen in Riverwood, Fremder."},{"de","Bei den Neun, was ist hier passiert?"},
 {"fr","J'ai un travail pour toi, si tu veux gagner quelques pièces."},{"fr","Fais attention aux bandits sur la route."},{"fr","Qui est là ? Montre-toi !"},
 {"fr","C'est tout ce que j'ai. Prends-le et va-t'en."},{"fr","Bienvenue à Riverwood, étranger."},{"fr","Par les Neuf, que s'est-il passé ici ?"},
 };
 int bad=0;
 for(auto&x:s){const char*g=DetectSourceLanguage(x.t); if(strcmp(g,x.l)){++bad;printf("MISS exp=%s got=%s %s\n",x.l,g,x.t);}}
 printf("held-out: %d/%zu\n",(int)(sizeof(s)/sizeof(s[0]))-bad,sizeof(s)/sizeof(s[0]));
}
