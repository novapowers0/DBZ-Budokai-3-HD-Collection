// SPDX-License-Identifier: MIT
#pragma once
#include <string_view>

// Frases propias del cierre de un duelo en el mapa. Ninguna procede de SB2.
namespace dbz3::another_road {

struct FraseCierre {
  std::string_view clave;
  const char *senzu_es, *senzu_en;  // cae, pero le queda una semilla
  const char *caido_es, *caido_en;  // cae y se retira
  const char *gana_es, *gana_en;
};

inline constexpr FraseCierre kFrasesCierre[] = {
    {"gok", "¡Uf, qué golpe! Dame un momento y seguimos.", "Phew, what a hit! Give me a second and we'll go on.",
     "Me has ganado. ¡La próxima vez entrenaré más!", "You got me. I'll train harder for next time!",
     "¡Ha sido un buen combate!", "That was a good fight!"},
    {"ghl", "¡Ay! ¡Todavía puedo pelear!", "Ouch! I can still fight!",
     "Lo siento... no he podido más.", "I'm sorry... that was all I had.",
     "¡Lo he conseguido! ¿Me ha visto alguien?", "I did it! Did anybody see that?"},
    {"ghm", "No bajaré la guardia otra vez.", "I won't drop my guard again.",
     "Me confié demasiado...", "I was too sure of myself...",
     "Déjalo aquí. No quiero hacerte más daño.", "Stop here. I don't want to hurt you any more."},
    {"vgt", "¡Maldición! ¡Esto no acaba así!", "Damn it! This isn't over!",
     "¿Yo, derrotado? ¡Imperdonable!", "Me, defeated? Unforgivable!",
     "¿Eso era todo? Aparta de mi camino.", "Was that all? Get out of my way."},
    {"trx", "¡Todavía puedo empuñar la espada!", "I can still hold my sword!",
     "Me falta mucho para alcanzar a mi padre...", "I still have a long way to go to match my father...",
     "Se acabó. Envaino la espada.", "It's over. I'm putting my sword away."},
    {"kll", "¡Espera, espera! ¡Aún me tengo en pie!", "Wait, wait! I'm still standing!",
     "Ya sabía yo que esto acabaría mal.", "I knew this was going to end badly.",
     "¿He ganado? ¡He ganado!", "I won? I won!"},
    {"pic", "Bien. Ahora iré en serio.", "Fine. Now I'll get serious.",
     "He calculado mal tu fuerza...", "I misjudged your strength...",
     "Te faltan años de entrenamiento.", "You need years of training."},
    {"frz", "¡Insolente! ¡Pagarás por este rasguño!", "How dare you! You'll pay for this scratch!",
     "¡No puede ser! ¡Soy el gran Freezer!", "It can't be! I am the great Frieza!",
     "Qué espectáculo tan lamentable.", "What a pitiful display."},
    {"18g", "Me has roto la manga. Muy mal.", "You tore my sleeve. Bad idea.",
     "Tsk... Me voy, esto ya no compensa.", "Tsk... I'm leaving, this isn't worth it.",
     "Espero que alguien me pague por esto.", "Somebody had better pay me for this."},
    {"cel", "Magnífico. Me regeneraré y seguiremos.", "Splendid. I'll regenerate and we'll continue.",
     "Mi perfección... superada...", "My perfection... surpassed...",
     "La perfección no admite rivales.", "Perfection has no rivals."},
    {"bul", "¡Aaargh! ¡Buu no roto!", "Aaargh! Buu not broken!",
     "Buu... no jugar más...", "Buu... no more play...",
     "¡Ji, ji! ¡Otro, otro!", "Hee hee! Another, another!"},
    {"coo", "Un golpe de suerte. No tendrás otro.", "A lucky blow. You won't get another.",
     "Imposible... ¿Vencido por alguien así?", "Impossible... Beaten by the likes of you?",
     "Has durado menos de lo que esperaba.", "You lasted less than I expected."},
    {"brl", "¡Graaah! ¡No me detendrás!", "Graaah! You won't stop me!",
     "¡Mi fuerza...! ¡Aaargh!", "My power...! Aaargh!",
     "¡Insecto! ¡Que venga el siguiente!", "Insect! Bring me the next one!"},
    {"gtx", "¡Tiempo muerto! ¡Vale, ya estoy!", "Time out! Okay, I'm ready!",
     "¡Es que se acababa la fusión!", "The fusion was running out, that's all!",
     "¡El gran Gotenks gana otra vez!", "The great Gotenks wins again!"},
    {"ggt", "No está mal. Sigamos.", "Not bad. Let's continue.",
     "Así que había alguien más fuerte...", "So there was someone stronger...",
     "Se acabó. No te levantes.", "It's over. Stay down."},
    {"vto", "¡Vaya! Ahora sí me divierto.", "Well now! This is getting fun.",
     "Je... Me he distraído jugando.", "Heh... I got careless playing around.",
     "¿Ya está? Si solo calentaba.", "Done already? I was just warming up."},
    {"pkh", "Buen ataque. No volverá a alcanzarme.", "Good attack. It won't reach me twice.",
     "Acepto la derrota. Has luchado bien.", "I accept defeat. You fought well.",
     "Tu técnica aún tiene huecos.", "Your technique still has openings."},
    {"jnb", "¡Je, je, je! ¡Eso hace cosquillas!", "Heh heh heh! That tickles!",
     "¡Gruaaah! ¡Me deshago...!", "Gruaaah! I'm coming apart...!",
     "¡Je, je! ¡Qué juguete más frágil!", "Heh heh! Such a fragile toy!"},
    {"ghf", "He sobrevivido a cosas peores.", "I've survived worse than this.",
     "No... Aún tenía gente que proteger...", "No... I still had people to protect...",
     "Mientras yo siga en pie, no pasarás.", "While I stand, you won't get past."},
    {"bum", "¡Buu enfadado! ¡Buu pega más fuerte!", "Buu angry! Buu hit harder!",
     "Buu cansado... Buu quiere dulces...", "Buu tired... Buu want candy...",
     "¡Buu gana! ¡Ahora, a merendar!", "Buu win! Now, snack time!"},
    {"bus", "Mi cuerpo se recompone. ¿Y el tuyo?", "My body mends itself. Does yours?",
     "¡No! ¡Yo debía devorarte!", "No! I was meant to devour you!",
     "Qué lástima. Ni para postre sirves.", "What a shame. You wouldn't even make dessert."},
    {"dbr", "¡Osado mortal! ¡Aún me queda magia!", "Bold mortal! I still have magic left!",
     "¡El rey de los demonios... de rodillas!", "The king of demons... on his knees!",
     "Arrodíllate ante el rey de los demonios.", "Kneel before the king of demons."},
    {"bdk", "He salido de batallas peores.", "I've walked away from worse battles.",
     "Así termina un soldado...", "So this is how a soldier ends...",
     "En mi escuadrón no durarías ni un día.", "You wouldn't last a day in my squad."},
    {"trf", "¡No puedo rendirme! ¡Aún no!", "I can't give up! Not yet!",
     "Perdonadme... Os toca a vosotros.", "Forgive me... It's up to you now.",
     "He de seguir. No hay tiempo que perder.", "I must go on. There's no time to lose."},
};

inline constexpr FraseCierre kFraseCierreComun{
    {}, "¡Aún puedo seguir!", "I can still go on!", "No puedo más...", "I can't go on...",
    "Este combate es mío.", "This fight is mine."};

constexpr const FraseCierre& FrasesCierreDe(std::string_view clave) {
  for (const auto& f : kFrasesCierre)
    if (f.clave == clave) return f;
  return kFraseCierreComun;
}

}  // namespace dbz3::another_road
