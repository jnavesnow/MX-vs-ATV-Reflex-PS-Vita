/* the original's trick list (StuntDatabase "StuntTable"), as StuntPreview.lua puts it together: tier by tier, every name once */
static const struct { int tier; const char* key; } STUNTS[] = {
    {1, "STR_BARHOP"}, {1, "STR_HEELCLICKER"}, {1, "STR_INDIANAIR"}, {1, "STR_LAZYBOY"},
    {1, "STR_UPCAN"}, {1, "STR_NACNAC"}, {1, "STR_NOHANDER"}, {1, "STR_SUPERMAN"},
    {1, "STR_TAUNT"}, {1, "STR_WHEELIE"}, {1, "STR_STOPPIE"}, {1, "STR_BACKFLIP"},
    {1, "STR_THREESIXTY"}, {1, "STR_WHIP"}, {2, "STR_DOUBLECANCAN"}, {2, "STR_DOUBLEGRAB"},
    {2, "STR_ELECTRICDEATH"}, {2, "STR_NINJANAC"}, {2, "STR_RODEO"}, {2, "STR_SHAOLIN"},
    {2, "STR_SUPERCAN"}, {2, "STR_SUPERMANSEATGRAB"}, {2, "STR_SWITCHBLADE"}, {2, "STR_SIDESADDLE"},
    {2, "STR_NOFOOTER"}, {3, "STR_9OCLOCKINDIANAIR"}, {3, "STR_9OCLOCKNAC"}, {3, "STR_CLIFFHANGER"},
    {3, "STR_CORDOVA"}, {3, "STR_HARTATTACK"}, {3, "STR_KOD"}, {3, "STR_RIGORMORTIS"},
    {3, "STR_ROCKSOLID"}, {3, "STR_TSUNAMI"}, {4, "STR_COROLLA"}, {4, "STR_DEADBODY"},
    {4, "STR_FLATLINER"}, {4, "STR_KODINDIANAIR"}, {4, "STR_RULER"}, {4, "STR_TWISTER"},
    {4, "STR_STREAMLINE"}, {4, "STR_BIZARRE"}, {4, "STR_BUZZSAW"},
};
