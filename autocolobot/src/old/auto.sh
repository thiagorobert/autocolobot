N=$1
UI=$2
CLEAN=$3

ML_SCRIPT=~/.local/share/colobot/savegame/thiago/program/ml.txt
cp ~/.local/share/colobot/autocolobot.ini ~/.local/share/colobot/colobot.ini

alarm() { perl -e 'alarm shift; exec @ARGV' "$@"; }

run_hypothesis() {
	echo "Running $N iterations for hypothesis ${1}..."

	echo "public class Settings {" > $ML_SCRIPT
	echo "	public int max_range = $2;" >> $ML_SCRIPT
	echo "	public int max_range_multiplier = $3;" >> $ML_SCRIPT
	echo "	public int approach_d = $4;" >> $ML_SCRIPT
	echo "	public int combat_d = $5;" >> $ML_SCRIPT
	echo "	public int max_attempts = $6;" >> $ML_SCRIPT
	echo "	public float recharge_treshold = $7;" >> $ML_SCRIPT
	echo "	public float critical_recharge_treshold = $8;" >> $ML_SCRIPT
	echo "	public float heal_treshold = $9;" >> $ML_SCRIPT
	echo "	public float critical_heal_treshold = ${10} ;" >> $ML_SCRIPT
	echo "	public float fire_duration = ${11};" >> $ML_SCRIPT
	echo "	public int fire_interval = ${12};" >> $ML_SCRIPT
	echo "	public int point_of_no_return_d = ${13};" >> $ML_SCRIPT
	echo "	public float spray_f = ${14};" >> $ML_SCRIPT
	echo "	public bool random = ${15};" >> $ML_SCRIPT

	echo "" >> $ML_SCRIPT

	echo "	public int tracked_shooter_freq = ${16};" >> $ML_SCRIPT
	echo "	public int bot_build_slack_s = ${17};" >> $ML_SCRIPT
	echo "}" >> $ML_SCRIPT

	echo "" >> $ML_SCRIPT

	echo "extern void object::settings() {" >> $ML_SCRIPT
	echo "	message(\"ML library loaded! Settings: \");" >> $ML_SCRIPT
	echo "	message(\"\" + new Settings());" >> $ML_SCRIPT
	echo "}" >> $ML_SCRIPT

	for I in `seq 1 $N`; do
		STAMP=`date +"%Y%m%d%H%M%S"`
		echo "New game! ID: $I"
		GAME_OUT="ml_out/${1}-game$I-$STAMP.out"
		echo "Saving output to $GAME_OUT"

		if [ -z "$CLEAN" ]; then
			cp ~/.local/share/colobot/savegame/thiago/program/b.txt ~/.local/share/colobot/savegame/thiago/saveTropica3/prog003002.txt
			cp $ML_SCRIPT ~/.local/share/colobot/savegame/thiago/saveTropica3/prog002002.txt
			cp ~/.local/share/colobot/savegame/thiago/program/l.txt ~/.local/share/colobot/savegame/thiago/saveTropica3/prog002003.txt
			cp ~/.local/share/colobot/savegame/thiago/program/m.txt ~/.local/share/colobot/savegame/thiago/saveTropica3/prog002004.txt
		fi
		if [ -z "$UI" ]; then
			COLOBOT_AUTOCOLOBOT=1 alarm 600 ./builddir/games/colobot --loglevel info --runscene missions303 --headless 2> $GAME_OUT
			cat $GAME_OUT | grep -B10 WIN
			cat $GAME_OUT | grep -B5 Alarm
		else
			COLOBOT_AUTOCOLOBOT=1 alarm 600 ./builddir/games/colobot --loglevel info --runscene missions303 2> $GAME_OUT
			cat $GAME_OUT | grep -B10 WIN
			cat $GAME_OUT | grep -B5 Alarm
		fi
	done
}


random() {
	DIFF=$(($2-$1+1))
	r=$(($(($RANDOM%$DIFF))+$1))
}

declare -a random_hypothesis

generate_random() {
	random 80 110
	max_range=$r
	random 2 5
	max_range_multiplier=$r
	random 25 55
	approach_d=$r
	random $r 60
	combat_d=$r
	random 5 9
	max_attempts=$r
	random 30 50
	recharge_treshold="0.$r"
	random 5 30
	critical_recharge_treshold="0.$r"
	random 10 45
	heal_treshold="0.$r"
	random 5 30
	critical_heal_treshold="0.$r"
	random 3 9
	fire_duration="0.$r"
	random 1 5
	fire_interval=$r
	random 110 250
	point_of_no_return=$r
	random 1 4
	spray_f="0.$r"
	random 10 11
	tracked_shooter_freq=$r
	random 0 30
	bot_build_slack_s=$r

	STAMP=`date +"%Y%m%d%H%M%S"`
	random_hypothesis=`echo "$STAMP $max_range $max_range_multiplier $approach_d $combat_d $max_attempts $recharge_treshold $critical_recharge_treshold $heal_treshold $critical_heal_treshold $fire_duration $fire_interval $point_of_no_return $spray_f false $tracked_shooter_freq $bot_build_slack_s"`
}


# main
default=("default" 100 2 30 35 7 0.40 0.15 0.30 0.15 0.05 2 150 0.1 false 10 0)
run_hypothesis ${default[@]}
exit
for I in `seq 1 $N`; do
	generate_random
	echo $random_hypothesis
	run_hypothesis ${random_hypothesis[@]}
done
