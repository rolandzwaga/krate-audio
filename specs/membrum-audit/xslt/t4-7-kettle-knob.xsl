<?xml version="1.0" encoding="UTF-8"?>
<!--
  t4-7-kettle-knob.xsl - the Physics detail row gains the Kettle knob (fix plan T4.7, MB-252; user ruling
  2026-11-25, option B: the Membrane's radiation damping is keyed by a new per-pad Kettle amount).
  Identity transform plus:

    1. A control tag "Kettle" = 327 (kKettleId, plugin_ids.h), after WireCoupling.
    2. The Physics detail row (y 348 / 378) goes from nine controls on a 42 px pitch to ten on a 38 px pitch,
       x = 12 + 38 i, with Kettle (an ArcKnob and its "Kettle" label) next to Air, which it belongs with:
         Damp b1   12 -> 12      Damp b3   54 -> 50      Air    96 -> 88      Kettle  (new) 126
         Scat     138 -> 164     Shell    180 -> 202     2nd   222 -> 240 (its toggle 225 -> 243)
         2Sz      264 -> 278     2Mat     306 -> 316     Tens  348 -> 354
       The last control ends at 382, inside the Physics fieldset (4..392). Sizes and every other attribute stay.
    3. The two comments that describe the Physics rows name the new control.

  Apply:  npx xslt3 -xsl:specs/membrum-audit/xslt/t4-7-kettle-knob.xsl
                    -s:plugins/membrum/resources/editor.uidesc -o:OUT
  No strip-space and no indent: whitespace text nodes are copied, so only the rewritten values and the two new
  elements are new. Then restore the file's own formatting on OUT (line ends, the attribute layout of the
  elements the serializer rewrote): the rewritten values and the inserted lines are the only change to keep.
-->
<xsl:stylesheet version="3.0"
                xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:xs="http://www.w3.org/2001/XMLSchema"
                xmlns:map="http://www.w3.org/2005/xpath-functions/map"
                exclude-result-prefixes="xs map">

  <xsl:output method="xml" encoding="UTF-8" indent="no"/>
  <xsl:mode on-no-match="shallow-copy"/>

  <!-- Detail-row origin moves, keyed by the view's old origin. -->
  <xsl:variable name="move" as="map(xs:string, xs:string)"
                select="map {
                  '54, 348'  : '50, 348',
                  '54, 378'  : '50, 378',
                  '96, 348'  : '88, 348',
                  '96, 378'  : '88, 378',
                  '138, 348' : '164, 348',
                  '138, 378' : '164, 378',
                  '180, 348' : '202, 348',
                  '180, 378' : '202, 378',
                  '225, 351' : '243, 351',
                  '222, 378' : '240, 378',
                  '264, 348' : '278, 348',
                  '264, 378' : '278, 378',
                  '306, 348' : '316, 348',
                  '306, 378' : '316, 378',
                  '348, 348' : '354, 348',
                  '348, 378' : '354, 378'
                }"/>

  <!-- The views of the detail row, by control tag or label title. -->
  <xsl:variable name="rowViews" as="xs:string*"
                select="('BodyDampingB3', 'AirLoading', 'ModeScatter', 'CouplingStrength', 'SecondaryEnabled',
                         'SecondarySize', 'SecondaryMaterial', 'TensionModAmt',
                         'Damp b3', 'Air', 'Scat', 'Shell', '2nd', '2Sz', '2Mat', 'Tens')"/>

  <!-- 1. control tag -->
  <xsl:template match="control-tags/control-tag[@name = 'WireCoupling']">
    <xsl:copy-of select="."/>
    <xsl:text>&#10;    </xsl:text>
    <control-tag name="Kettle" tag="327"/>
  </xsl:template>

  <!-- 3. the two comments that describe the Physics rows -->
  <xsl:template match="comment()[normalize-space(.) = 'Physics: primary 6 knobs + detail 9 knobs (Phase 8A/8C/8D/8E)']">
    <xsl:comment> Physics: primary 6 knobs + detail 10 controls (Phase 8A/8C/8D/8E, T4.7) </xsl:comment>
  </xsl:template>
  <xsl:template match="comment()[normalize-space(.) = 'Detail row: damping, air, scatter, shell coupling, secondary body, tension']">
    <xsl:comment> Detail row: damping, air, kettle, scatter, shell coupling, secondary body, tension </xsl:comment>
  </xsl:template>

  <!-- 2a. move the row's views -->
  <xsl:template match="view[(@control-tag, @title) = $rowViews][map:contains($move, string(@origin))]">
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'">
            <xsl:attribute name="origin" select="map:get($move, string(.))"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy-of select="."/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
    </xsl:copy>
    <!-- 2b. Kettle after the Air label -->
    <xsl:if test="@title = 'Air' and @origin = '96, 378'">
      <xsl:text>&#10;        </xsl:text>
      <view class="ArcKnob" control-tag="Kettle" origin="126, 348" size="28, 28" arc-color="accent" arc-width="2.5"/>
      <xsl:text>&#10;        </xsl:text>
      <view class="CTextLabel" title="Kettle" origin="126, 378" size="28, 10" font="label-font" font-color="text-secondary" transparent="true" horizontal-alignment="center"/>
    </xsl:if>
  </xsl:template>

</xsl:stylesheet>
