"""Multiple linear regression analysis of autocolobot data."""

import sys

import hypothesis
import matplotlib.pyplot as plt
import parse
import pandas
from sklearn import linear_model

HELP = """
"""


if __name__ == '__main__':

    OPTS = sys.argv[1:-1]

    if 'help' in OPTS:
        print(HELP)
        sys.exit(0)

#max_range, max_range_multiplier, approach_d, combat_d, max_attempts, recharge_treshold, critical_recharge_treshold, heal_treshold, critical_heal_treshold, fire_duration, fire_interval, point_of_no_return_d, spray_f, random, tracked_shooter_freq, bot_build_slack_s,win_ratio
    df = pandas.read_csv("data.csv")
    X = df[['tracked_shooter_freq', 'fire_duration']]
    y = df['win_ratio']
    regr = linear_model.LinearRegression()
    regr.fit(X, y)
    #print(df.head(10))
    print("\n**** Dataframe info:\n")
    print(df.info())
    print("\n\n**** Dataframe correlation table:\n")
    print(df.corr())
    print("\n\n**** Dataframe boxplot:\n")
    print(df[['tracked_shooter_freq', 'fire_duration', 'win_ratio']].boxplot())
    print("\n\n**** Dataframe plot:\n")
    for field in "max_range,max_range_multiplier,approach_d,combat_d,max_attempts,recharge_treshold,critical_recharge_treshold,heal_treshold,critical_heal_treshold,fire_duration,fire_interval,point_of_no_return_d,tracked_shooter_freq,bot_build_slack_s,win_ratio".split(','):
        ax = df[[field, 'win_ratio']].plot(secondary_y=[field])
    #df.plot()
    plt.show()
    print("\n\n**** Regression prediction:\n")
    print(regr.predict([[9, 0.5]]))
    print("\n\n**** Regression coef:\n")
    print(regr.coef_)

