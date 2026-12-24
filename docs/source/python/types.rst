.. _c104.Types:

Types and information classes
#############################

The protocol names every kind of information by a type identification, for example ``M_ME_NC_1`` or its number 13. In c104 a point is created with an **information class**; the type identification follows from the class and from ``Point.timestamped``. This page translates in both directions. It is generated from the module by ``tests/doc_tables.py``.

>>> point = station.add_point(io_address=11, info=c104.ShortInfo(0.0))  # M_ME_NC_1
>>> point = station.add_point(io_address=12, info=c104.ShortInfo(0.0), timestamped=True)  # M_ME_TF_1

From a point list that names types, ``c104.Information.from_type`` is the shortest way: it creates the information class of the type with its default value, and a type with time tag makes the point ``timestamped``.

>>> info = c104.Information.from_type(c104.Type.M_ME_TF_1)  # a c104.ShortInfo
>>> point = station.add_point(io_address=13, info=info)  # M_ME_TF_1

Monitor direction
-----------------

States, measured values and counters, sent by the server.

.. list-table::
   :header-rows: 1
   :widths: 30 24 23 23

   * - Information class
     - Value
     - Without time tag
     - With time tag
   * - :ref:`c104.SingleInfo`
     - ``bool``
     - ``M_SP_NA_1`` (1)
     - ``M_SP_TB_1`` (30)
   * - :ref:`c104.DoubleInfo`
     - ``c104.Double``
     - ``M_DP_NA_1`` (3)
     - ``M_DP_TB_1`` (31)
   * - :ref:`c104.StepInfo`
     - ``c104.Int7``
     - ``M_ST_NA_1`` (5)
     - ``M_ST_TB_1`` (32)
   * - :ref:`c104.BinaryInfo`
     - ``c104.Byte32``
     - ``M_BO_NA_1`` (7)
     - ``M_BO_TB_1`` (33)
   * - :ref:`c104.NormalizedInfo`
     - ``c104.NormalizedFloat``
     - ``M_ME_NA_1`` (9)
     - ``M_ME_TD_1`` (34)
   * - :ref:`c104.ScaledInfo`
     - ``c104.Int16``
     - ``M_ME_NB_1`` (11)
     - ``M_ME_TE_1`` (35)
   * - :ref:`c104.ShortInfo`
     - ``float``
     - ``M_ME_NC_1`` (13)
     - ``M_ME_TF_1`` (36)
   * - :ref:`c104.BinaryCounterInfo`
     - ``int``
     - ``M_IT_NA_1`` (15)
     - ``M_IT_TB_1`` (37)
   * - :ref:`c104.StatusAndChanged`
     - ``c104.PackedSingle``
     - ``M_PS_NA_1`` (20)
     - —
   * - :ref:`c104.NormalizedValueInfo`
     - ``c104.NormalizedFloat``
     - ``M_ME_ND_1`` (21)
     - —
   * - :ref:`c104.ProtectionEventInfo`
     - ``c104.EventState``
     - —
     - ``M_EP_TD_1`` (38)
   * - :ref:`c104.ProtectionStartInfo`
     - ``c104.StartEvents``
     - —
     - ``M_EP_TE_1`` (39)
   * - :ref:`c104.ProtectionCircuitInfo`
     - ``c104.OutputCircuits``
     - —
     - ``M_EP_TF_1`` (40)

Control direction
-----------------

Commands and set points, sent by the client.

.. list-table::
   :header-rows: 1
   :widths: 30 24 23 23

   * - Information class
     - Value
     - Without time tag
     - With time tag
   * - :ref:`c104.SingleCmd`
     - ``bool``
     - ``C_SC_NA_1`` (45)
     - ``C_SC_TA_1`` (58)
   * - :ref:`c104.DoubleCmd`
     - ``c104.Double``
     - ``C_DC_NA_1`` (46)
     - ``C_DC_TA_1`` (59)
   * - :ref:`c104.StepCmd`
     - ``c104.Step``
     - ``C_RC_NA_1`` (47)
     - ``C_RC_TA_1`` (60)
   * - :ref:`c104.NormalizedCmd`
     - ``c104.NormalizedFloat``
     - ``C_SE_NA_1`` (48)
     - ``C_SE_TA_1`` (61)
   * - :ref:`c104.ScaledCmd`
     - ``c104.Int16``
     - ``C_SE_NB_1`` (49)
     - ``C_SE_TB_1`` (62)
   * - :ref:`c104.ShortCmd`
     - ``float``
     - ``C_SE_NC_1`` (50)
     - ``C_SE_TC_1`` (63)
   * - :ref:`c104.BinaryCmd`
     - ``c104.Byte32``
     - ``C_BO_NA_1`` (51)
     - ``C_BO_TA_1`` (64)

Parameters
----------

Parameters of measured values, loaded by the client and reported by the server.

.. list-table::
   :header-rows: 1
   :widths: 30 24 23 23

   * - Information class
     - Value
     - Without time tag
     - With time tag
   * - :ref:`c104.NormalizedParameter`
     - ``c104.NormalizedFloat``
     - ``P_ME_NA_1`` (110)
     - —
   * - :ref:`c104.ScaledParameter`
     - ``c104.Int16``
     - ``P_ME_NB_1`` (111)
     - —
   * - :ref:`c104.ShortParameter`
     - ``float``
     - ``P_ME_NC_1`` (112)
     - —

By number
---------

Every type identification of IEC 60870-5-101 and IEC 60870-5-104 the module knows, and what stands for it in c104.

.. list-table::
   :header-rows: 1
   :widths: 10 20 70

   * - Number
     - Type
     - In c104
   * - 1
     - ``M_SP_NA_1``
     - :ref:`c104.SingleInfo`
   * - 2
     - ``M_SP_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 3
     - ``M_DP_NA_1``
     - :ref:`c104.DoubleInfo`
   * - 4
     - ``M_DP_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 5
     - ``M_ST_NA_1``
     - :ref:`c104.StepInfo`
   * - 6
     - ``M_ST_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 7
     - ``M_BO_NA_1``
     - :ref:`c104.BinaryInfo`
   * - 8
     - ``M_BO_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 9
     - ``M_ME_NA_1``
     - :ref:`c104.NormalizedInfo`
   * - 10
     - ``M_ME_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 11
     - ``M_ME_NB_1``
     - :ref:`c104.ScaledInfo`
   * - 12
     - ``M_ME_TB_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 13
     - ``M_ME_NC_1``
     - :ref:`c104.ShortInfo`
   * - 14
     - ``M_ME_TC_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 15
     - ``M_IT_NA_1``
     - :ref:`c104.BinaryCounterInfo`
   * - 16
     - ``M_IT_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 17
     - ``M_EP_TA_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 18
     - ``M_EP_TB_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 19
     - ``M_EP_TC_1``
     - time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported
   * - 20
     - ``M_PS_NA_1``
     - :ref:`c104.StatusAndChanged`
   * - 21
     - ``M_ME_ND_1``
     - :ref:`c104.NormalizedValueInfo`
   * - 30
     - ``M_SP_TB_1``
     - :ref:`c104.SingleInfo`, ``timestamped=True``
   * - 31
     - ``M_DP_TB_1``
     - :ref:`c104.DoubleInfo`, ``timestamped=True``
   * - 32
     - ``M_ST_TB_1``
     - :ref:`c104.StepInfo`, ``timestamped=True``
   * - 33
     - ``M_BO_TB_1``
     - :ref:`c104.BinaryInfo`, ``timestamped=True``
   * - 34
     - ``M_ME_TD_1``
     - :ref:`c104.NormalizedInfo`, ``timestamped=True``
   * - 35
     - ``M_ME_TE_1``
     - :ref:`c104.ScaledInfo`, ``timestamped=True``
   * - 36
     - ``M_ME_TF_1``
     - :ref:`c104.ShortInfo`, ``timestamped=True``
   * - 37
     - ``M_IT_TB_1``
     - :ref:`c104.BinaryCounterInfo`, ``timestamped=True``
   * - 38
     - ``M_EP_TD_1``
     - :ref:`c104.ProtectionEventInfo`
   * - 39
     - ``M_EP_TE_1``
     - :ref:`c104.ProtectionStartInfo`
   * - 40
     - ``M_EP_TF_1``
     - :ref:`c104.ProtectionCircuitInfo`
   * - 45
     - ``C_SC_NA_1``
     - :ref:`c104.SingleCmd`
   * - 46
     - ``C_DC_NA_1``
     - :ref:`c104.DoubleCmd`
   * - 47
     - ``C_RC_NA_1``
     - :ref:`c104.StepCmd`
   * - 48
     - ``C_SE_NA_1``
     - :ref:`c104.NormalizedCmd`
   * - 49
     - ``C_SE_NB_1``
     - :ref:`c104.ScaledCmd`
   * - 50
     - ``C_SE_NC_1``
     - :ref:`c104.ShortCmd`
   * - 51
     - ``C_BO_NA_1``
     - :ref:`c104.BinaryCmd`
   * - 58
     - ``C_SC_TA_1``
     - :ref:`c104.SingleCmd`, ``timestamped=True``
   * - 59
     - ``C_DC_TA_1``
     - :ref:`c104.DoubleCmd`, ``timestamped=True``
   * - 60
     - ``C_RC_TA_1``
     - :ref:`c104.StepCmd`, ``timestamped=True``
   * - 61
     - ``C_SE_TA_1``
     - :ref:`c104.NormalizedCmd`, ``timestamped=True``
   * - 62
     - ``C_SE_TB_1``
     - :ref:`c104.ScaledCmd`, ``timestamped=True``
   * - 63
     - ``C_SE_TC_1``
     - :ref:`c104.ShortCmd`, ``timestamped=True``
   * - 64
     - ``C_BO_TA_1``
     - :ref:`c104.BinaryCmd`, ``timestamped=True``
   * - 70
     - ``M_EI_NA_1``
     - end of initialization: ``Station.signal_initialized`` (server), ``Client.on_station_initialized``
   * - 100
     - ``C_IC_NA_1``
     - interrogation: ``Connection.interrogation``; the server answers with its points (:ref:`c104.Groups`)
   * - 101
     - ``C_CI_NA_1``
     - counter interrogation: ``Connection.counter_interrogation`` (:ref:`c104.IntegratedTotals`)
   * - 102
     - ``C_RD_NA_1``
     - read command: ``Point.read`` of a client point; the server answers with the point
   * - 103
     - ``C_CS_NA_1``
     - clock synchronization: ``Connection.clock_sync``, ``Server.on_clock_sync``
   * - 104
     - ``C_TS_NA_1``
     - test command without time tag: excluded by IEC 60870-5-104, not sent
   * - 105
     - ``C_RP_NA_1``
     - reset process: ``Connection.reset_process``, ``Server.on_reset_process``
   * - 106
     - ``C_CD_NA_1``
     - delay acquisition: not part of IEC 60870-5-104, not supported
   * - 107
     - ``C_TS_TA_1``
     - test command: ``Connection.test``; the server mirrors it
   * - 110
     - ``P_ME_NA_1``
     - :ref:`c104.NormalizedParameter`
   * - 111
     - ``P_ME_NB_1``
     - :ref:`c104.ScaledParameter`
   * - 112
     - ``P_ME_NC_1``
     - :ref:`c104.ShortParameter`
   * - 113
     - ``P_AC_NA_1``
     - parameter activation: ``Point.set_periodic_transmission``, ``Server.on_parameter_activation``
   * - 120
     - ``F_FR_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 121
     - ``F_SR_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 122
     - ``F_SC_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 123
     - ``F_LS_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 124
     - ``F_AF_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 125
     - ``F_SG_NA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 126
     - ``F_DR_TA_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`
   * - 127
     - ``F_SC_NB_1``
     - file transfer, handled by the module: :ref:`c104.FileTransfer`

Types of the private range (136 to 255) have no class. ``Server.on_receive_asdu`` and ``Connection.on_receive_asdu`` see them, ``send_asdu`` sends them: :ref:`c104.SecurityAudits`.
