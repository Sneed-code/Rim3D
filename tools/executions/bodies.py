"""The people of the executions' films and checks, from a slight adult to a huge one, beside those of the shared preview (mocap/pair/cast.py). All adults."""
import cast

for n, v in dict(slight=(.90, 1., .35, .5, ["male_casualsuit06"], "shoes03", "short02", "middleage_lightskinned_male_diffuse.png"),
                 huge=(1.06, 1., 1., .8, ["male_casualsuit04"], "shoes02", "short04", "middleage_lightskinned_male_diffuse2.png"),
                 smith=(1.04, 1., .75, .85, ["male_casualsuit03"], "shoes01", "short02", "middleage_darkskinned_male_diffuse.png"),
                 drifter=(1.0, 1., .45, .55, ["male_casualsuit05"], "shoes04", "short01", "middleage_lightskinned_male_diffuse2.png")).items(): cast._c[n] = cast.P(*v)
